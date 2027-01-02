/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 * Ported from ra2-decomp (GPL-3.0-or-later), Copyright 2026 ra2-decomp contributors.
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include <algorithm>
#include <list>

#include "slavemgr.h"

#include "_map.h"
#include "_rules.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "classids.h"
#include "crc.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "map.h"
#include "rules.h"
#include "savestream.h"
#include "techtype.h"
#include "tracker.h"
#include "unit.h"
#include "unittype.h"
#include "voc.h"
#include "vector.h"


static constexpr int THINK_DELAY = 10;			// Frames between decisions.
static constexpr int ORDER_IDLE_THINKS = 15;	// How long an ordered slave stands before going back to work.
static constexpr int RESCAN_DELAY = 150;		// Frames between long searches that found nothing.


static int Cells(int leptons)
{
	return(leptons / CELL_LEPTON);
}


// Takes a slave off whatever it was doing and leaves it standing.
static void Stop_Slave(FootClass & slave)
{
	slave.Assign_Target(NULL);
	slave.Assign_Destination(NULL);
	slave.Assign_Mission(MISSION_GUARD);
	slave.Commence();
}


static void Move_Slave(FootClass & slave, Cell const & cell)
{
	slave.Assign_Destination(&Map[cell]);
	slave.Assign_Mission(MISSION_MOVE);
	slave.Commence();
}


SlaveManagerClass::SlaveManagerClass(TechnoClass * master, TechnoTypeClass const & config) :
	BASECLASS(),
	Master(master),
	SlaveType(config.Enslaves),
	OriginalHouse(master->House),
	RegenRate(config.SlaveRegenRate),
	ReloadRate(config.SlaveReloadRate),
	Controllable(config.IsSlaveControllable),
	Defends(config.IsSlaveDefends),
	FreedTo(config.SlaveFreedTo)
{
	Create_ID();
	SlaveManagers.Add(this);
	HousePtrTracker.Add(this);
	master->SlaveManager = this;

	Nodes.resize(std::max(config.SlavesNumber, 0));
	for (Node & node : Nodes) {
		Create_Slave(node);
	}
}


SlaveManagerClass::SlaveManagerClass(void) :
	BASECLASS()
{
	SlaveManagers.Add(this);
	HousePtrTracker.Add(this);
}


SlaveManagerClass::~SlaveManagerClass(void)
{
	for (Node & node : Nodes) {
		if (node.Slave != nullptr) {
			node.Slave->SlaveOwner = NULL;
		}
	}
	if (Master != nullptr && Master->SlaveManager == this) {
		Master->SlaveManager = nullptr;
	}
	Detach_This_From_All(this, true);
	HousePtrTracker.Delete(this);
	SlaveManagers.Delete(this);
}


ClassID SlaveManagerClass::Class_ID(void) const
{
	return(ClassID_SlaveManagerClass);
}


// Only the house is handled here. Limbo() also sends this with all set, and slaves go into limbo
// every time they unload, so it says nothing about a slave or master dying. They are dropped by
// Unlink() instead.
void SlaveManagerClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);
	if (all && target == OriginalHouse) {
		OriginalHouse = nullptr;
	}
}


void SlaveManagerClass::Reset(void)
{
	while (SlaveManagers.Count()) {
		delete SlaveManagers[0];
	}
}


void SlaveManagerClass::Update_All(void)
{
	// By index, since making slaves and deploying masters add to the list. Removal is deferred.
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass * const techno = Technos[index];

		// A slave never gets slaves of its own while it is one.
		if (techno->IsActive && !techno->IsInLimbo && techno->Strength > 0 && techno->SlaveManager == nullptr
				&& techno->SlaveOwner == NULL && techno->TClass->Enslaves != NULL && techno->TClass->SlavesNumber > 0) {
			new SlaveManagerClass(techno, *techno->TClass);
		}
	}

	for (int index = 0; index < SlaveManagers.Count(); index++) {
		SlaveManagerClass * const manager = SlaveManagers[index];
		TechnoClass const * const master = manager->Master;
		if (master != nullptr && master->IsActive && !master->IsInLimbo && master->Strength > 0) {
			manager->AI();
		}
	}
}


void SlaveManagerClass::Transfer(TechnoClass & from, TechnoClass & to)
{
	SlaveManagerClass * const manager = from.SlaveManager;
	if (manager == nullptr) {
		return;
	}
	if (to.SlaveManager != nullptr) {
		to.SlaveManager->Release_Slaves(NULL);
		delete to.SlaveManager;
	}
	from.SlaveManager = nullptr;
	to.SlaveManager = manager;

	manager->Master = &to;
	for (Node & node : manager->Nodes) {
		if (node.Slave != nullptr) {
			node.Slave->SlaveOwner = &to;
		}
	}

	// A vehicle that has just deployed starts work where it stands.
	manager->Set_State(to.RTTI == RTTI_BUILDING ? MasterState::WORKING : MasterState::SCANNING);
}


void SlaveManagerClass::Unlink(TechnoClass & object)
{
	if (object.SlaveOwner != NULL && object.SlaveOwner->SlaveManager != nullptr) {
		object.SlaveOwner->SlaveManager->Lost_Slave(object);
	}
	object.SlaveOwner = NULL;

	delete object.SlaveManager;		// The destructor clears the links.
}


void SlaveManagerClass::Create_Slave(Node & node)
{
	node.Slave = static_cast<FootClass *>(SlaveType->Create_One_Of(Master->House));
	if (node.Slave != nullptr) {
		node.Slave->Limbo();
		node.Slave->SlaveOwner = Master;
		node.Slave->IsTeamRecruitable = false;
		node.Slave->IsAutocreateRecruitable = false;
		node.State = SlaveState::WAITING;
		node.Timer = 0;
		node.IdleThinks = 0;
	}
}


void SlaveManagerClass::AI(void)
{
	Harvest();
	if (ThinkTimer == 0) {
		ThinkTimer = THINK_DELAY;
		Update_Slaves();
		Update_Owner();
	}
}


// Runs every frame, because HarvestRate may be shorter than the think delay.
void SlaveManagerClass::Harvest(void)
{
	for (Node & node : Nodes) {
		FootClass * const slave = node.Slave;
		if (node.State != SlaveState::HARVESTING || slave == nullptr || slave->IsInLimbo || node.HarvestTimer != 0) {
			continue;
		}
		node.HarvestTimer = std::max(slave->TClass->HarvestRate, 1);

		CellClass & cell = Map[slave->Center_Coord()];
		int const room = slave->TClass->Capacity - static_cast<int>(slave->Storage.Get_Total_Amount());
		if (room > 0 && cell.Land_Type() == LAND_TIBERIUM) {
			TiberiumType const type = cell.Tiberium_Type_Here();
			int const taken = cell.Reduce_Tiberium(1);
			if (taken > 0) {
				slave->Storage.Increase_Amount(taken, type);
			}
		}
	}
}


void SlaveManagerClass::Update_Slaves(void)
{
	for (Node & node : Nodes) {
		FootClass * const slave = node.Slave;

		if (node.State == SlaveState::DEAD) {
			if (node.Timer == 0) {
				Create_Slave(node);
			}
			continue;
		}
		if (slave == nullptr) {
			node.State = SlaveState::DEAD;
			node.Timer = RegenRate;
			continue;
		}

		bool const inside = node.State == SlaveState::WAITING || node.State == SlaveState::RESTING;
		if (slave->IsInLimbo && !inside) {
			node.State = SlaveState::ORDERED;		// Aboard a transport.
			node.IdleThinks = 0;
			continue;
		}
		if (!inside && Defends && slave->TarCom != NULL) {
			continue;		// Let it fight.
		}

		switch (node.State) {
			case SlaveState::WAITING:
				// A building sends none out until it has finished building up.
				if (State == MasterState::SCANNING_AGAIN || (State == MasterState::WORKING && Master->RTTI != RTTI_BUILDING)) {
					Send_Out(node);
				}
				break;

			case SlaveState::SCANNING: {
				Cell const cell = slave->Search_For_Tiberium(Cells(Rule->SlaveMinerSlaveScan), false);
				if (cell != CELL_NONE && slave->TClass->Capacity > slave->Storage.Get_Total_Amount()) {
					Move_Slave(*slave, cell);
					node.State = SlaveState::MOVING;
				} else {
					Send_Home(node);
				}
				break;
			}

			case SlaveState::MOVING:
				if (Map[slave->Center_Coord()].Land_Type() == LAND_TIBERIUM) {
					Stop_Slave(*slave);
					node.HarvestTimer = std::max(slave->TClass->HarvestRate, 1);
					node.State = SlaveState::HARVESTING;
				} else if (slave->NavCom == NULL) {
					node.State = SlaveState::SCANNING;
				}
				break;

			case SlaveState::HARVESTING:
				if (slave->Storage.Get_Total_Amount() >= slave->TClass->Capacity) {
					Send_Home(node);
				} else if (Map[slave->Center_Coord()].Land_Type() != LAND_TIBERIUM) {
					node.State = SlaveState::SCANNING;
				}
				break;

			case SlaveState::RETURNING:
				if (Has_Arrived(*slave)) {
					Unload(*slave);
					Stop_Slave(*slave);
					slave->Limbo();
					node.Timer = ReloadRate;
					node.State = SlaveState::RESTING;
				} else if (slave->NavCom == NULL) {
					Send_Home(node);
				}
				break;

			case SlaveState::RESTING:
				if (node.Timer == 0) {
					slave->Strength = slave->TClass->MaxStrength;
					node.State = SlaveState::WAITING;
				}
				break;

			case SlaveState::ORDERED:
				if (!slave->IsInLimbo && slave->NavCom == NULL && slave->TarCom == NULL
						&& (slave->Get_Mission() == MISSION_GUARD || slave->Get_Mission() == MISSION_GUARD_AREA)) {
					if (++node.IdleThinks >= ORDER_IDLE_THINKS) {
						node.State = SlaveState::SCANNING;
					}
				} else {
					node.IdleThinks = 0;
				}
				break;

			default:
				break;
		}
	}
}


// The master's own behavior: a mobile master finds tiberium, drives to it and deploys, and a
// deployed one packs up when the field runs out.
void SlaveManagerClass::Update_Owner(void)
{
	UnitClass * const unit = Master->RTTI == RTTI_UNIT ? static_cast<UnitClass *>(Master) : nullptr;
	BuildingClass * const building = Master->RTTI == RTTI_BUILDING ? static_cast<BuildingClass *>(Master) : nullptr;

	// Only a vehicle that deploys has somewhere to go. Any other master works where it is.
	bool const mobile_miner = unit != nullptr && unit->Class->DeploysInto != NULL;
	bool const settled = building != nullptr
			&& building->Get_Mission() != MISSION_CONSTRUCTION && building->Get_Mission() != MISSION_DECONSTRUCTION;

	if (!mobile_miner && building == nullptr) {
		State = MasterState::WORKING;
		return;
	}

	switch (State) {
		case MasterState::READY:
			if (settled) {
				Set_State(MasterState::SCANNING_AGAIN);
			} else if (mobile_miner && unit->NavCom == NULL && unit->Get_Mission() == MISSION_GUARD) {
				// The computer starts at once. A player's miner waits out the kick delay first.
				bool const waited = ::Frame - LastScanFrame > Rule->SlaveMinerKickFrameDelay;
				if ((!Master->House->Is_Human_Player() && ::Frame - LastScanFrame > RESCAN_DELAY) || Map[Master->Center_Coord()].Land_Type() == LAND_TIBERIUM
						|| (waited && Find_Tiberium(Cells(Rule->SlaveMinerShortScan)) != CELL_NONE)) {
					Set_State(MasterState::SCANNING);
				}
			}
			break;

		case MasterState::SCANNING: {
			if (unit == nullptr) {
				Set_State(MasterState::READY);
				break;
			}
			if (unit->NavCom != NULL) {
				Set_State(MasterState::TRAVELLING);
				break;
			}
			Cell cell = Find_Tiberium(Cells(Rule->SlaveMinerLongScan));
			if (cell != CELL_NONE) {
				cell = Find_Deploy_Cell(cell);
			}
			if (cell == CELL_NONE) {
				Set_State(MasterState::READY);
			} else {
				Move_Slave(*unit, cell);		// The same move order serves the master.
				Set_State(MasterState::TRAVELLING);
			}
			break;
		}

		case MasterState::TRAVELLING:
		case MasterState::DEPLOYING:
			if (unit == nullptr) {
				Set_State(MasterState::READY);
			} else if (unit->NavCom == NULL) {
				bool const deploying = State == MasterState::DEPLOYING;
				// On success the manager moves to the building, and this object goes with it.
				if (unit->Try_To_Deploy()) {
					if (Master == unit) {
						Set_State(MasterState::DEPLOYING);		// Still turning to face.
					}
				} else {
					Set_State(deploying ? MasterState::SCANNING : MasterState::DEPLOYING);
				}
			}
			break;

		case MasterState::WORKING:
			if (building != nullptr) {
				if (settled) {
					Set_State(MasterState::SCANNING_AGAIN);
				}
			} else {
				Set_State(MasterState::TRAVELLING);
			}
			break;

		case MasterState::SCANNING_AGAIN: {
			if (building == nullptr) {
				Set_State(MasterState::READY);
				break;
			}
			if (building->Class->UndeploysInto == NULL || Find_Tiberium(Cells(Rule->SlaveMinerShortScan)) != CELL_NONE) {
				break;
			}
			if (::Frame - LastScanFrame <= RESCAN_DELAY) {
				break;
			}
			LastScanFrame = ::Frame;
			Cell const field = Find_Tiberium(Cells(Rule->SlaveMinerLongScan));
			if (field == CELL_NONE) {
				break;
			}
			Cell const site = Find_Deploy_Cell(field);
			if (site != CELL_NONE && Distance(site, field) + Cells(Rule->SlaveMinerScanCorrection) < Distance(Master->Center_Coord().As_Cell(), field)) {
				// The target left on the building is where the vehicle drives once unpacked.
				// Undeploy() and not a plain deconstruct order, which would sell the building.
				building->ArchiveTarget = &Map[site];
				building->Undeploy();
				if (building->Get_Mission() == MISSION_DECONSTRUCTION) {
					Stand_Down();
					Set_State(MasterState::PACKING_UP);
				}
			}
			break;
		}

		case MasterState::PACKING_UP:
			if (unit != nullptr) {
				Set_State(MasterState::SCANNING);
			} else if (settled) {
				Set_State(MasterState::SCANNING_AGAIN);		// The undeploy was called off.
			}
			break;
	}
}


Cell SlaveManagerClass::Dock_Cell(void) const
{
	Cell cell = Master->Center_Coord().As_Cell();
	if (Master->RTTI == RTTI_BUILDING) {
		BuildingClass const & building = static_cast<BuildingClass const &>(*Master);
		cell = building.PositionCell + Cell(building.Class->Width(), building.Class->Height(false) / 2);
	}
	return(cell);
}


// Next to any cell of the master counts as home, so no master needs an entrance.
bool SlaveManagerClass::Has_Arrived(FootClass const & slave) const
{
	Cell corner = Master->Center_Coord().As_Cell();
	int width = 1;
	int height = 1;
	if (Master->RTTI == RTTI_BUILDING) {
		BuildingClass const & building = static_cast<BuildingClass const &>(*Master);
		corner = building.PositionCell;
		width = building.Class->Width();
		height = building.Class->Height(false);
	}

	Cell const at = slave.Center_Coord().As_Cell();
	int const dx = std::max({corner.X - at.X, 0, at.X - (corner.X + width - 1)});
	int const dy = std::max({corner.Y - at.Y, 0, at.Y - (corner.Y + height - 1)});
	return(std::max(dx, dy) <= 1);
}


void SlaveManagerClass::Send_Out(Node & node)
{
	FootClass & slave = *node.Slave;
	Cell const cell = Map.Nearby_Location(Dock_Cell(), slave.TClass->Speed);
	if (cell == CELL_NONE) {
		return;
	}

	Coord coord = Map[cell].Center_Coord();
	if (slave.RTTI == RTTI_INFANTRY) {
		coord = Map.Closest_Free_Spot(coord, false);
	}
	if (coord != COORD_NONE && slave.Unlimbo(coord, DIR_N)) {
		node.State = SlaveState::SCANNING;
	}
}


void SlaveManagerClass::Send_Home(Node & node)
{
	Cell const cell = Map.Nearby_Location(Dock_Cell(), node.Slave->TClass->Speed);
	if (cell != CELL_NONE) {
		Move_Slave(*node.Slave, cell);
	}
	node.State = SlaveState::RETURNING;
}


void SlaveManagerClass::Unload(FootClass & slave)
{
	for (int slot = slave.Storage.First_Used_Slot(); slot != -1; slot = slave.Storage.First_Used_Slot()) {
		int const amount = static_cast<int>(slave.Storage.Decrease_Amount(static_cast<int>(slave.Storage.Get_Total_Amount()), slot));
		if (amount <= 0) {
			break;
		}
		Master->House->Harvested(amount, static_cast<TiberiumType>(slot), INCOME_HARVESTED);
	}
}


// The nearest ring holding tiberium wins, and the richest cell in that ring.
Cell SlaveManagerClass::Find_Tiberium(int radius) const
{
	Cell const center = Master->Center_Coord().As_Cell();
	MZoneType const mzone = Master->TClass->MZone;

	Cell best = CELL_NONE;
	int best_value = -1;
	auto const look = [&](Cell const & cell) {
		if (Map.In_Local_Radar(cell) && Map[cell].Land_Type() == LAND_TIBERIUM && Map[cell].Tiberium_Value() > best_value
				&& (Master->RTTI == RTTI_BUILDING || Map.Is_Same_Cell_Zone(center, cell, mzone))) {
			best = cell;
			best_value = Map[cell].Tiberium_Value();
		}
	};

	look(center);
	for (int ring = 1; ring < radius && best == CELL_NONE; ring++) {
		for (int step = -ring; step <= ring; step++) {
			look(center + Cell(step, -ring));
			look(center + Cell(step, ring));
			look(center + Cell(-ring, step));
			look(center + Cell(ring, step));
		}
	}
	return(best);
}


Cell SlaveManagerClass::Find_Deploy_Cell(Cell const & cell) const
{
	BuildingTypeClass const * type = nullptr;
	if (Master->RTTI == RTTI_BUILDING) {
		type = static_cast<BuildingClass const &>(*Master).Class;
	} else {
		type = Master->TClass->DeploysInto;
	}
	int const width = type != nullptr ? type->Width() : 1;
	int const height = type != nullptr ? type->Height(false) : 1;

	Cell found = Map.Nearby_Location(cell, SPEED_TRACK, Map.Get_Cell_Zone(Master->Center_Coord().As_Cell(), MZONE_NORMAL, false),
			MZONE_NORMAL, false, Point2D(width, height), true, false, false, false, cell);
	if (found == CELL_NONE) {
		return(CELL_NONE);
	}

	// A vehicle deploys one cell up and left of where it stands.
	if (width > 2) {
		found = found + Cell(1, 0);
	}
	if (height > 2) {
		found = found + Cell(0, 1);
	}
	return(found);
}


void SlaveManagerClass::Set_State(MasterState state)
{
	State = state;
	LastScanFrame = ::Frame;
}


void SlaveManagerClass::Lost_Slave(TechnoClass const & slave)
{
	for (Node & node : Nodes) {
		if (node.Slave == &slave) {
			node.Slave->SlaveOwner = NULL;
			node.Slave = nullptr;
			node.State = SlaveState::DEAD;
			node.Timer = RegenRate;
		}
	}
}


void SlaveManagerClass::Release_Slaves(TechnoClass const * killer)
{
	HouseClass * const neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	HouseClass * house = neutral;
	if (FreedTo == SlaveFreeType::KILLER && killer != NULL) {
		house = killer->House;
	} else if (FreedTo == SlaveFreeType::OWNER && OriginalHouse != NULL && !OriginalHouse->IsDefeated) {
		house = OriginalHouse;
	}

	FootClass const * first = nullptr;
	for (Node & node : Nodes) {
		FootClass * const slave = node.Slave;
		node.Slave = nullptr;
		node.State = SlaveState::DEAD;
		if (slave == nullptr) {
			continue;
		}
		slave->SlaveOwner = NULL;

		if (slave->IsInLimbo) {
			// One resting inside dies with the master. One aboard a transport is left alone.
			if (!slave->IsInTransport) {
				slave->Delete_Me();
			}
			continue;
		}
		if (house == NULL) {
			int damage = slave->Strength;
			slave->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true);
			continue;
		}

		slave->Captured(house);
		slave->IsTeamRecruitable = true;
		Stop_Slave(*slave);
		if (first == nullptr) {
			first = slave;
		}
	}

	if (first != nullptr && !ScenarioInit && Rule->SlavesFreeSound != VOC_NONE) {
		Sound_Effect(Rule->SlavesFreeSound, first->Center_Coord());
	}
}


// The slaves go with a captured master.
void SlaveManagerClass::Master_Captured(HouseClass * newowner)
{
	for (Node & node : Nodes) {
		if (node.Slave == nullptr) {
			continue;
		}
		if (!node.Slave->IsInLimbo) {
			node.Slave->Captured(newowner);
		} else if (!node.Slave->IsInTransport) {
			// A slave inside the master is replaced rather than captured where nothing is.
			node.Slave->SlaveOwner = NULL;
			node.Slave->Delete_Me();
			Create_Slave(node);
		}
	}
}


void SlaveManagerClass::Ordered(TechnoClass const & slave)
{
	for (Node & node : Nodes) {
		if (node.Slave == &slave) {
			node.State = SlaveState::ORDERED;
			node.IdleThinks = 0;
		}
	}
}


// The master was given an order: drop what everyone is doing and come home.
void SlaveManagerClass::Stand_Down(void)
{
	Set_State(MasterState::READY);
	for (Node & node : Nodes) {
		if (node.Slave != nullptr && !node.Slave->IsInLimbo && node.State != SlaveState::ORDERED) {
			Stop_Slave(*node.Slave);
			node.State = SlaveState::RETURNING;
		}
	}
}


void SlaveManagerClass::Node::Serialize(SaveStreamClass & stream)
{
	stream.Serialize(Slave);
	stream.Serialize(State);
	stream.Serialize(Timer);
	stream.Serialize(HarvestTimer);
	stream.Serialize(IdleThinks);
}


void SlaveManagerClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);
	stream.Serialize(Master);
	stream.Serialize(Nodes);
	stream.Serialize(SlaveType);
	stream.Serialize(OriginalHouse);
	stream.Serialize(RegenRate);
	stream.Serialize(ReloadRate);
	stream.Serialize(Controllable);
	stream.Serialize(Defends);
	stream.Serialize(FreedTo);
	stream.Serialize(State);
	stream.Serialize(LastScanFrame);
	stream.Serialize(ThinkTimer);
}


void SlaveManagerClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(Master != nullptr ? Master->Fetch_ID() : 0);
	crc(static_cast<int>(State));
	for (Node const & node : Nodes) {
		crc(static_cast<int>(node.State));
		crc(node.Slave != nullptr ? node.Slave->Fetch_ID() : 0);
	}
}
