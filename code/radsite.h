/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "abstract.h"
#include "cell.h"
#include "ftimer.h"
#include "mempool.h"
#include "timer.h"

#include <vector>

class BuildingClass;
class CRCEngine;
class FootClass;
class HouseClass;
class LightSourceClass;
class RadTypeClass;
class TechnoClass;
class WeaponTypeClass;
template<class T> class DynamicVectorClass;


/*
**	A patch of radiation around a base cell. It writes its level into each cell that it
**	covers, takes it back step by step, and glows while it lasts.
*/
class RadSiteClass : public AbstractClass
{
	MEMORY_POOL_GLUE(RadSiteClass)

		typedef AbstractClass BASECLASS;

	public:

		// What became of an object that radiation was dealt to.
		enum class DamagingState
		{
			Dead,
			Ignore,
			Continue
		};

		RadSiteClass(void);
		virtual ~RadSiteClass(void) override;

		virtual void Compute_CRC(CRCEngine & crc) const override;
		virtual RTTIType Fetch_RTTI(void) const override { return(RTTI_RADSITE); }
		virtual ClassID Class_ID(void) const override;
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Detach(AbstractClass const * target, bool all = true) override;
		virtual void AI(void) override;

		virtual HousesType Owner(void) const override;
		virtual HouseClass * Owner_HouseClass(void) const override { return(HouseOwner); }
		virtual Coord Center_Coord(void) const override;

		// Makes a site for a weapon's hit. The weapon can be NULL.
		static RadSiteClass * Create_Instance(Cell cell, int spread, int amount, WeaponTypeClass const * weapon, TechnoClass * shooter);

		static void Update_All(void);
		static void Reset(void);

		// Deals what is due this frame. Either call may destroy the object.
		void Damage_Foot(FootClass & foot);
		void Damage_Building(BuildingClass & building);

		void Set_Base_Cell(Cell cell) { BaseCell = cell; }
		Cell Get_Base_Cell(void) const { return(BaseCell); }
		void Set_Spread(int spread);
		int Get_Spread(void) const { return(Spread); }
		void Set_Rad_Level(int amount);

		// The level at the center, by the life that is left.
		int Get_Rad_Level(void) const;

		int Get_Rad_Time_Left(void) const { return(RadTimeLeft); }
		RadTypeClass const * Get_Type(void) const { return(Type); }
		WeaponTypeClass const * Get_Weapon(void) const { return(Weapon); }
		TechnoClass * Get_Tech_Owner(void) const { return(TechOwner); }

		// Feeds the site with another hit.
		void Add(int amount);

		// Sets up the timers and the light, and irradiates the cells.
		void Activate(void);
		void Deactivate(void);
		void Radiate(void);
		void Decrease_Radiation(void);
		void Decrease_Light(void);

		// The level that the site gives a cell before any decay.
		double Get_Rad_Level_At(Cell cell) const;

		DamagingState Apply_Radiation_Damage(TechnoClass & target, int damage);

	private:

		bool Count_Building_Hit(BuildingClass * building);

		CDTimerClass<FrameTimerClass> RadLevelTimer;
		CDTimerClass<FrameTimerClass> RadLightTimer;

		LightSourceClass * LightSource;

		Cell BaseCell;

		// In cells, and in leptons from the center of the base cell.
		int Spread;
		int SpreadInLeptons;

		int RadLevel;
		int LevelSteps;

		// The light as it was when the site was last activated.
		int Intensity;
		int TintRed;
		int TintGreen;
		int TintBlue;
		int IntensitySteps;
		int IntensityDecrement;

		// In frames.
		int RadDuration;
		int RadTimeLeft;
		int CreationFrame;

		RadTypeClass const * Type;
		WeaponTypeClass const * Weapon;

		// The shooter and its house, when the type gives them the credit.
		TechnoClass * TechOwner;
		HouseClass * HouseOwner;
		bool IsNoOwner;

		std::vector<BuildingClass *> HitBuildings;
		std::vector<int> HitCounts;
};
