/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "parasite.h"

#include "_map.h"
#include "_rtti.h"
#include "anim.h"
#include "building.h"
#include "ccrand.h"
#include "cell.h"
#include "crc.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "infantry.h"
#include "infatype.h"
#include "limboparasite.h"
#include "mouse.h"
#include "savestream.h"
#include "squidparasite.h"
#include "sun.h"
#include "techtype.h"
#include "tracker.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>
#include <vector>

// TODO :
// - Parasite exit on air should drop like a bomb
// - becarefull when unlimboing on invalid cell, it should be deleted instead of unlimboing on invalid cell
// 

//----------------------------------------------------------------------------
// Lookups
//----------------------------------------------------------------------------

// The owner's weapon that carries this warhead, whatever its slot.
static WeaponTypeClass * Weapon_With(TechnoClass const & owner, WarheadTypeClass const & warhead)
{
	TechnoTypeClass const * type = owner.Techno_Type_Class();
	for (int slot = 0; slot < TechnoTypeClass::WEAPON_SLOT_COUNT; slot++) {
		WeaponTypeClass * weapon = type->Get_Weapon(slot)->Weapon;
		if (weapon != nullptr && weapon->WarheadPtr == &warhead) {
			return(weapon);
		}
	}
	return(nullptr);
}


static ParasiteClass * Find_By_Owner(TechnoClass const * owner)
{
	for (int i = 0; i < Parasites.Count(); i++) {
		ParasiteClass * parasite = Parasites[i];
		if (!parasite->Is_Inactive() && parasite->Get_Owner() == owner) {
			return(parasite);
		}
	}
	return(nullptr);
}


static bool Has_Squid(FootClass const & host)
{
	return(std::ranges::any_of(host.AttachedParasites, [](ParasiteClass const * parasite) { return(parasite->Is_Squid()); }));
}


//----------------------------------------------------------------------------
// Lifetime
//----------------------------------------------------------------------------

ParasiteClass::ParasiteClass(FootClass * owner, WeaponTypeClass * weapon) :
	BASECLASS(),
	Owner(owner),
	Weapon(weapon)
{
	Create_ID();
	Parasites.Add(this);
	ObjectPtrTracker.Add(this);
}


ParasiteClass::ParasiteClass(void) :
	BASECLASS()
{
	Parasites.Add(this);
	ObjectPtrTracker.Add(this);
}


ParasiteClass::~ParasiteClass(void)
{
	ObjectsToDelete.Delete(this);
	ObjectPtrTracker.Delete(this);
	Parasites.Delete(this);
}


// Call before the map's objects are destroyed.
void ParasiteClass::Reset(void)
{
	while (Parasites.Count() > 0) {
		if (Parasites[0]->Victim != nullptr) {
			Parasites[0]->Victim->AttachedParasites.clear();
		}
		delete Parasites[0];
	}
}


// Deletion is deferred, because this runs from inside tracker and host loops.
void ParasiteClass::Release(void)
{
	if (IsFinished) {
		return;
	}
	On_Release();

	if (Victim != nullptr) {
		std::erase(Victim->AttachedParasites, this);
		Victim = nullptr;
	}
	Owner = nullptr;
	IsFinished = true;
	ObjectsToDelete.Add(this);
}


void ParasiteClass::Kill_Owner(void)
{
	FootClass * const owner = Owner;
	Release();
	if (owner != nullptr) {
		owner->Strength = 0;
		owner->Delete_Me();
	}
}


void ParasiteClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Owner);
	stream.Serialize(Victim);
	stream.Serialize(Weapon);
	stream.Serialize(SuppressionTimer);
	stream.Serialize(IsFinished);
}


void ParasiteClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	if (Owner != nullptr) crc(Owner->Fetch_ID());
	if (Victim != nullptr) crc(Victim->Fetch_ID());
	crc((int)SuppressionTimer);
	crc(IsFinished);
}


void ParasiteClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);

	if (IsFinished || !all) {
		return;
	}
	if (target == Owner) {
		Release();
		return;
	}
	if (target == Victim) {
		Victim_Lost();
	}
}


//----------------------------------------------------------------------------
// Getting in
//----------------------------------------------------------------------------

bool ParasiteClass::Can_Infect(TechnoClass const & owner, AbstractClass const * target, WarheadTypeClass const & warhead)
{
	if (!owner.Is_Foot() || target == nullptr || target == &owner || target->RTTI == RTTI_BUILDING) {
		return(false);
	}

	FootClass const * victim = (FootClass const *)target->RTTI ;
	if (victim == nullptr || victim->IsInLimbo || !victim->IsActive || victim->Strength <= 0) {
		return(false);
	}
	if (!victim->Techno_Type_Class()->IsParasiteable) {
		return(false);
	}
	if ((int)victim->AttachedParasites.size() >= victim->Techno_Type_Class()->MaxParasites) {
		return(false);
	}
	if (!warhead.IsSquidParasite) {
		return(true);
	}

	// A squid needs water, and two would fight over the victim's tilt.
	return(!Has_Squid(*victim) && victim->Get_Cell_Ptr()->Land_Type() == LAND_WATER);
}


bool ParasiteClass::May_Fire(TechnoClass const & owner, AbstractClass const * target, WarheadTypeClass const & warhead)
{
	if (!Can_Infect(owner, target, warhead)) {
		return(false);
	}

	FootClass const * victim = (FootClass const *)target->RTTI ;
	if (Frame < victim->ParasiteImmuneFrame) {
		return(false);
	}

	// The owner can't leap between a bridge and the ground below it.
	bool const levels_apart = abs(owner.PositionCoord.Z - victim->PositionCoord.Z) > LEVEL_LEPTON_H * 2;
	return(owner.IsOnBridge == victim->IsOnBridge || !levels_apart);
}


bool ParasiteClass::Is_Inside(TechnoClass const * owner, ObjectClass const * host)
{
	ParasiteClass const * parasite = Find_By_Owner(owner);
	return(parasite != nullptr && parasite->Victim == host);
}


bool ParasiteClass::Is_Inside_Anything(TechnoClass const * owner)
{
	return(Find_By_Owner(owner) != nullptr);
}


void ParasiteClass::Launch(TechnoClass & owner, AbstractClass * target, int firedframe)
{
	//make sure it is correct befor calling these , really
	FootClass * const foot = static_cast<FootClass *>(&owner);

	// A short grace period, so that a volley doesn't all go for one victim.
	FootClass * const victim = (FootClass *)target->RTTI ;
	if (victim != nullptr) {
		victim->ParasiteImmuneFrame = firedframe + 20;
	}

	foot->IsReselectOnParasiteExit = foot->IsSelected;
	foot->Limbo();
}


void ParasiteClass::Impact(TechnoClass * owner, WarheadTypeClass const & warhead, AbstractClass * target)
{
	// A second cluster hit finds the owner already inside.
	if (owner == nullptr || !owner->Is_Foot() || !owner->IsInLimbo || Find_By_Owner(owner) != nullptr) {
		return;
	}

	FootClass * const foot = static_cast<FootClass *>(owner);
	WeaponTypeClass * const weapon = Weapon_With(*owner, warhead);
	if (weapon == nullptr || !Can_Infect(*owner, target, warhead)) {
		Launch_Failed(owner);
		return;
	}

	ParasiteClass * parasite = nullptr;
	if (warhead.IsSquidParasite) {
		parasite = new SquidParasiteClass(foot, weapon);
	} else {
		parasite = new LimboParasiteClass(foot, weapon);
	}
	parasite->Attach(*static_cast<FootClass *>(target));
}


void ParasiteClass::Attach(FootClass & victim)
{
	Victim = &victim;
	victim.AttachedParasites.push_back(this);
	Owner->Locomotion->Force_Track(-1, victim.PositionCoord);
	On_Attach();
}


void ParasiteClass::Launch_Failed(TechnoClass * owner)
{
	if (owner == nullptr || !owner->Is_Foot() || !owner->IsInLimbo) {
		return;
	}

	FootClass * const foot = static_cast<FootClass *>(owner);
	// A limboed object keeps the position it fired from.
	Cell cell = foot->Get_Cell();
	if (!foot->Unlimbo(Map[cell].Cell_Coord(), DIR_N)) {
		cell = foot->Nearby_Location();
		if (cell == CELL_NONE || !foot->Unlimbo(Map[cell].Cell_Coord(), DIR_N)) {
			foot->Delete_Me();
			return;
		}
	}
	foot->Look();
	foot->Assign_Target(nullptr);
	foot->Assign_Destination(nullptr);
	foot->Enter_Idle_Mode(false, true);
}


//----------------------------------------------------------------------------
// While inside
//----------------------------------------------------------------------------

void ParasiteClass::Update_Hosted(FootClass & host)
{
	if (host.AttachedParasites.empty()) {
		return;
	}

	// An update can kill the host or eject others, so walk a copy.
	std::vector<ParasiteClass *> const attached = host.AttachedParasites;
	for (ParasiteClass * parasite : attached) {
		if (!parasite->IsFinished) {
			parasite->Update();
		}
	}
}


void ParasiteClass::Damage_Victim(bool lethal)
{
	WarheadTypeClass const * warhead = Weapon->WarheadPtr;
	if (warhead->ParasiteDamagingChance < 1.0 && !Probability_Of(warhead->ParasiteDamagingChance)) {
		return;
	}

	WeaponTypeClass const * weapon = warhead->ParasiteDamagingWeapon != nullptr ? warhead->ParasiteDamagingWeapon : Weapon;
	int damage = lethal ? Victim->Strength : weapon->Attack;
	Victim->Take_Damage(damage, 0, weapon->WarheadPtr, Owner, lethal, true);
}


void ParasiteClass::Host_Damaged(FootClass & host, int damage, TechnoClass * source, WarheadTypeClass const * warhead)
{
	if (host.AttachedParasites.empty()) {
		return;
	}
	if (warhead != nullptr && warhead->IsRemoveParasites) {
		Evict_All(host, 0);
		if (source != nullptr) {
			source->Assign_Target(nullptr);
		}
		return;
	}
	if (damage < 0) {
		Evict_All(host, 50);
		return;
	}

	// Enough damage from outside suppresses a parasite, which then dies if it must leave.
	for (ParasiteClass * parasite : host.AttachedParasites) {
		if (source == parasite->Owner) {
			continue;
		}
		int const threshold = parasite->Owner->Techno_Type_Class()->SuppressionThreshold;
		if (damage > threshold) {
			parasite->SuppressionTimer = damage * 2 - threshold;
		}
	}
}


void ParasiteClass::Evict_All(FootClass & host, int suppression)
{
	std::vector<ParasiteClass *> const attached = host.AttachedParasites;
	for (ParasiteClass * parasite : attached) {
		if (parasite->IsFinished) {
			continue;
		}
		if (suppression > 0) {
			parasite->SuppressionTimer = suppression;
		}
		parasite->Exit();
	}
}


//----------------------------------------------------------------------------
// Getting out
//----------------------------------------------------------------------------

void ParasiteClass::Restore_Owner(void)
{
	FootClass * const owner = Owner;

	VocType const sound = owner->Techno_Type_Class()->ParasiteExitSound;
	if (sound != VOC_NONE) {
		Sound_Effect(sound, owner->PositionCoord);
	}
	if (owner->IsReselectOnParasiteExit && owner->House->Is_Player_Control()) {
		owner->Select();
	}
	owner->IsReselectOnParasiteExit = false;

	owner->Assign_Archive_Target(nullptr);
	owner->Assign_Target(nullptr);
	owner->Assign_Destination(nullptr);
	owner->Enter_Idle_Mode(false, true);
	owner->Look();
}


void ParasiteClass::Exit(void)
{
	if (IsFinished || Victim == nullptr) {
		return;
	}

	// Leave on the side the victim isn't heading into.
	DirType const facing = Victim->PrimaryFacing.Current();
	FacingType const face = facing.As_Dir8();
	DirType const out = (face >= FACING_N && face <= FACING_E) ? facing.Right_90() : facing.Left_90();

	Cell cell;
	if (!Choose_Exit_Cell(cell, out.As_Dir8())) {
		Victim->ParalysisTimer = 0;
		Kill_Owner();
		return;
	}

	TechnoTypeClass const * type = Owner->Techno_Type_Class();
	if (!Map[cell].Is_Clear_To_Move(type->Speed, false, false, Map.Get_Cell_Zone(cell, type->MZone), type->MZone)) {
		cell = Victim->Nearby_Location();
	}

	FootClass * const owner = Owner;
	FootClass * const victim = Victim;
	if (cell == CELL_NONE || !Can_Exist_On_Victim_Cell() || !owner->Unlimbo(Map[cell].Cell_Coord(), out.As_Dir256())) {
		Kill_Owner();
	} else {
		Restore_Owner();
		owner->ParalysisTimer = Weapon->ROF * 3;
		Release();
	}
	if (victim->AttachedParasites.empty()) {
		victim->ParalysisTimer = 0;
	}
}


bool ParasiteClass::Can_Exist_On_Victim_Cell(void) const
{
	if (Victim == nullptr || Victim->In_Air()) {
		return(false);
	}

	CellClass const * cell = Victim->Get_Cell_Ptr();
	if (!Is_Water_Bound()) {
		if (Owner->Fetch_RTTI() == RTTI_UNIT && cell->Cell_Terrain() != nullptr) {
			return(false);
		}
		LandType const land = cell->Land_Type();
		bool const impassable = (land == LAND_WATER || land == LAND_BEACH || land == LAND_ROCK);
		if (impassable && !cell->IsUnderBridge) {
			return(false);
		}
	}
	return(cell->Cell_Building() == nullptr);
}


Coord ParasiteClass::Find_Detach_Coord(void)
{
	bool const is_unit = Owner->Fetch_RTTI() == RTTI_UNIT;

	if (Can_Exist_On_Victim_Cell()) {
		Coord coord = Victim->PositionCoord;
		if (is_unit) {
			coord = Map[coord].Cell_Coord();
			if (Victim->IsOnBridge) {
				coord.Z += BRIDGE_LEPTON_HEIGHT;
			}
		}
		Owner->IsOnBridge = Victim->IsOnBridge;
		return(coord);
	}

	CellClass * const here = Victim->Get_Cell_Ptr();
	CellClass & next = here->Adjacent_Cell(Victim->PrimaryFacing.Current().As_Dir8());
	if (!Is_Water_Bound()) {
		LandType const land = next.Land_Type();
		bool const impassable = (land == LAND_WATER || land == LAND_BEACH || land == LAND_ROCK);
		if (impassable && !next.IsUnderBridge) {
			return(COORD_NONE);
		}
	}

	Coord coord = next.Closest_Free_Spot(next.Cell_Coord());
	if (coord == COORD_NONE) {
		return(COORD_NONE);
	}
	if (is_unit) {
		coord = Map[coord].Cell_Coord();
	}

	bool const onbridge = Map[coord].IsUnderBridge && (Victim->IsOnBridge || coord.Z < here->Cell_Coord().Z);
	Owner->IsOnBridge = onbridge;
	if (onbridge) {
		coord.Z += BRIDGE_LEPTON_HEIGHT;
	}
	return(coord);
}


// The victim died or left the map with the owner still inside.
void ParasiteClass::Victim_Lost(void)
{
	if (!GameActive) {
		Victim = nullptr;
		Release();
		return;
	}
	if ((int)SuppressionTimer > 0) {
		Kill_Owner();
		return;
	}

	Coord coord = Find_Detach_Coord();

	// Land units fall from a victim that was high up.
	bool const falling = !Is_Water_Bound() && Victim->HeightAGL > 200;
	if (falling) {
		coord = Victim->PositionCoord;
	}

	Dir256 const dir = Victim->PrimaryFacing.Current().As_Dir256();

	ScenarioInit++;
	bool const placed = coord != COORD_NONE && Owner->Unlimbo(coord, dir);
	ScenarioInit--;

	if (!placed) {
		Kill_Owner();
		return;
	}
	Owner->IsFalling = falling;
	Restore_Owner();
	Release();
}
