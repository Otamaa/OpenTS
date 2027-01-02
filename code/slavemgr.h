/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 * Ported from ra2-decomp (GPL-3.0-or-later), Copyright 2026 ra2-decomp contributors.
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "slavetype.hh"

#include "abstract.h"
#include "coord.h"
#include "ftimer.h"
#include "timer.h"

#include <vector>

class CRCEngine;
class FootClass;
class HouseClass;
class SaveStreamClass;
class TechnoClass;
template<class T> class DynamicVectorClass;
class TechnoTypeClass;


// A master's slaves: sends them out to gather tiberium, takes in what they bring back, replaces
// the dead, and frees them when the master is lost. Owned by the master. Slaves may be infantry
// or vehicles.
class SlaveManagerClass : public AbstractClass
{
		typedef AbstractClass BASECLASS;

	public:
		enum class SlaveState : int {
			WAITING,		// Inside the master, ready to go out.
			SCANNING,
			MOVING,
			HARVESTING,
			RETURNING,
			RESTING,		// Inside the master after unloading.
			DEAD,			// Waiting for a replacement.
			ORDERED,		// Doing what the player said. Controllable slaves only.
		};

		enum class MasterState : int {
			READY,
			SCANNING,
			TRAVELLING,
			DEPLOYING,
			WORKING,
			SCANNING_AGAIN,
			PACKING_UP,
		};

		struct Node
		{
			FootClass * Slave = nullptr;
			SlaveState State = SlaveState::DEAD;
			CDTimerClass<FrameTimerClass> Timer;		// Replacement or rest.
			CDTimerClass<FrameTimerClass> HarvestTimer;
			int IdleThinks = 0;

			void Serialize(SaveStreamClass & stream);
		};

		SlaveManagerClass(TechnoClass * owner, TechnoTypeClass const & config);
		SlaveManagerClass(void);
		virtual ~SlaveManagerClass(void) override;
		SlaveManagerClass(SlaveManagerClass const &) = delete;
		SlaveManagerClass & operator = (SlaveManagerClass const &) = delete;

		virtual RTTIType Fetch_RTTI(void) const override {return(RTTI_SLAVEMANAGER);}
		virtual ClassID Class_ID(void) const override;
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Compute_CRC(CRCEngine & crc) const override;
		virtual void Detach(AbstractClass const * target, bool all = true) override;
		virtual void AI(void) override;

		// Makes managers for new masters and runs every manager. Call it outside the object AI.
		static void Update_All(void);
		static void Reset(void);

		// Moves the slaves from a master to what it turned into.
		static void Transfer(TechnoClass & from, TechnoClass & to);

		// Drops every link to an object that is leaving the game.
		static void Unlink(TechnoClass & object);


		void Lost_Slave(TechnoClass const & slave);
		void Release_Slaves(TechnoClass const * killer);
		void Master_Captured(HouseClass * newowner);
		void Ordered(TechnoClass const & slave);
		void Stand_Down(void);

		bool Is_Controllable(void) const { return(Controllable); }
		bool Can_Defend(void) const { return(Defends); }

		TechnoClass * Master = nullptr;		// Not Owner, which AbstractClass uses for the house.

	private:
		void Create_Slave(Node & node);
		void Update_Slaves(void);
		void Update_Owner(void);
		void Harvest(void);
		void Send_Out(Node & node);
		void Send_Home(Node & node);
		void Unload(FootClass & slave);
		bool Has_Arrived(FootClass const & slave) const;
		Cell Dock_Cell(void) const;
		Cell Find_Tiberium(int radius) const;
		Cell Find_Deploy_Cell(Cell const & cell) const;
		void Set_State(MasterState state);

		std::vector<Node> Nodes;		// Fixed size once built, so pointers into it stay put.
		TechnoTypeClass const * SlaveType = nullptr;
		HouseClass * OriginalHouse = nullptr;
		int RegenRate = 0;
		int ReloadRate = 0;
		bool Controllable = false;
		bool Defends = false;
		SlaveFreeType FreedTo = SlaveFreeType::KILLER;
		MasterState State = MasterState::READY;
		int LastScanFrame = 0;
		CDTimerClass<FrameTimerClass> ThinkTimer;
};
