/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once


#include "ftimer.h"
#include "nodes.h"
#include "object.h"
#include "priority.h"
#include "timer.h"
#include "stage.h"

#include "theater.hh"

class CCINIClass;

template<class T>
class DynamicVectorClass;

class VeinholeTypeClass;

class VeinholeMonsterClass : public ObjectClass
{
	MEMORY_POOL_GLUE(VeinholeMonsterClass)

		typedef ObjectClass BASECLASS;

	public:
		/*---------------------------------------------------------------------
		**	Constructors, Destructors, and overloaded operators.
		*/
		VeinholeMonsterClass(void);
		VeinholeMonsterClass(Cell const & cell, VeinholeTypeClass const * type = NULL);
		~VeinholeMonsterClass(void) override;

		virtual ClassID Class_ID(void) const override;

		/*---------------------------------------------------------------------
		**	Member function prototypes.
		*/

		static VeinholeMonsterClass * Get_Monster_At(Cell const & cell);
		static VeinholeMonsterClass * Get_Vein_Owner_At(Cell const & cell);

		// Places a veinhole and its head overlay; NULL if the ground cannot take one.
		static VeinholeMonsterClass * Spawn(Cell const & cell, VeinholeTypeClass const * type);

		// Reads and writes the map's [Veinholes] section, which names a type for a cell.
		static void Read_INI(CCINIClass const & ini);
		static void Write_INI(CCINIClass & ini);

		VeinholeTypeClass const & Type_Of(void) const;
		void Set_Type(VeinholeTypeClass const * type);

		// Lays the starting ring of veins around a newly placed veinhole.
		void Seed_Veins(void);

		// False if the cell or a cardinal neighbor belongs to a veinhole of another type.
		bool Can_Claim(Cell const & cell) const;

		static void Update_All(void);
		virtual void AI(void) override;
		static void Draw_All(void);
		static void Init(TheaterType theater);
		void Draw_It(void);
		virtual ResultType Take_Damage(int & damage, int distance, WarheadTypeClass const * warhead, TechnoClass * source, bool forced=false, bool=false) override;
		static bool Can_Monster_Go_Here(Cell const & cell);
		static void Reset(void);
		void Grow(void);
		void Shrink(void);
		static void Init_Vein_Growth_System(bool clear);
		static void Deinit_Vein_Growth_System(void);
		void Build_Growth_Queue(void);
		void Build_Shrinking_Queue(void);
		static void Clear_Global_Data(void);
		void Clear_Growth(void);
		void Destroy_Monster(void);
		static void Remove_Dead(void);
		static bool Load_All(SaveStreamClass & stream);
		static bool Save_All(SaveStreamClass & stream);
		void Reduce_Veins_At(CellClass * cellptr);

		virtual void Serialize(SaveStreamClass & stream) override;

		virtual RTTIType Fetch_RTTI(void) const override {return(RTTI_VEINHOLEMONSTER);}
		virtual LayerType In_Which_Layer(void) const override {return(LAYER_NONE);}

		virtual ObjectTypeClass const * Class_Of(void) const override;

	public:
		// Counts what was added since the queue was built. Taking a cell out doesn't change it.
		int GrowthCount;

		PriorityQueueClass<CellNode> GrowthQueue;

		CDTimerClass<FrameTimerClass> GrowthTimer;

		// One entry per cell, see Map_Cell_Index. True if the cell belongs to this monster.
		bool * GrowthState;

		int CurrentState;

		int DesiredState;

		StageClass Control;

		// The monster attacks while this runs.
		CDTimerClass<FrameTimerClass> LogicTimer;

		Cell CellID;

		int ShapeFrame;

		// The object stays until all its veins are gone.
		bool IsDead;

		// True after the gas of this attack was released.
		bool IsToPuffGas;

		// Cells with fully grown veins.
		int VeinCount;

		// Which kind of veinhole this is; NULL stands for the default type.
		VeinholeTypeClass const * Type;

		static DynamicVectorClass<VeinholeMonsterClass *> VeinholeMonsters;

		enum {
			IDLE,		// Closed.
			ALERT,		// Something is near.
			ATTACKING,	// Was damaged.
			DYING,		// Was killed and closes.
			STATE_COUNT,

			FRAME_COUNT = 12,
		};

	private:
		// Gives connected veins to living veinholes of this type; true if any moved.
		bool Hand_Over_Veins(void);

		bool Is_Foreign(int index) const;
		bool Is_Claimed_By_Other(int index) const;

		static void const * MonsterShape;
};
