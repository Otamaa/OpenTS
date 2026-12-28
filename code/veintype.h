/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "abstype.h"
#include "vector.h"

#include "theater.hh"

class CCINIClass;
class ParticleTypeClass;
class TerrainTypeClass;
class WarheadTypeClass;


// One kind of veinhole. A key left out of the rules follows the global veinhole rule.
class VeinholeTypeClass : public AbstractTypeClass
{
	MEMORY_POOL_GLUE(VeinholeTypeClass)

		typedef AbstractTypeClass BASECLASS;

	public:
		VeinholeTypeClass(char const * ininame = NULL);
		virtual ~VeinholeTypeClass(void) override;

		virtual ClassID Class_ID(void) const override;
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Detach(AbstractClass const * target, bool all = true) override;
		virtual RTTIType Fetch_RTTI(void) const override { return(RTTI_VEINHOLETYPE); }
		virtual void Compute_CRC(CRCEngine & crc) const override;
		virtual int Fetch_Heap_ID(void) const override { return(HeapID); }
		virtual bool Read_INI(CCINIClass const & ini) override;

		static VeinholeTypeClass * Find_Or_Make(char const * name);
		static VeinholeTypeClass * From_Name(char const * name);

		// The first listed type. It is created if the rules list none.
		static VeinholeTypeClass * Default(void);

		TerrainTypeClass const * Terrain_Type(void) const;
		WarheadTypeClass const * Attack_Warhead(void) const;
		int Max_Growth(void) const;
		int Growth_Rate(void) const;
		int Shrink_Rate(void) const;
		int Damage(void) const;

		// NULL means the caller should use the theater's standard veinhole artwork.
		void const * Image_Data(TheaterType theater) const;

		int HeapID;

		TerrainTypeClass const * TerrainType;
		WarheadTypeClass const * Warhead;
		ParticleTypeClass * GasParticle;

		// The artwork's file name without the theater suffix.
		TStringID<24> Image;

		int MaxGrowth;
		int GrowthRate;
		int ShrinkRate;
		int VeinDamage;

		// Remaps the monster and its veins; -1 keeps the player's scheme.
		int Color;

		bool IsRandomMapAllowed;

	private:
		mutable void const * CachedImage;
		mutable int CachedTheater;
};

extern DynamicVectorClass<VeinholeTypeClass *> VeinholeTypes;
