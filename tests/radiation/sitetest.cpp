/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Runs the real radsite.cpp against the stand-in engine in engine.h: how a site irradiates
// cells, decays, expires, merges and damages. Rendering, saving and the real engine's
// object handling are not covered.
//
// Needs no game data.

#include "engine.h"
#include "radmath.h"
#include "globals.h"
#include "radsite.h"

#include "doctest/doctest.h"


// Every test starts with one radiation type, an empty map and no sites.
struct World
{
	WarheadTypeClass Warhead;
	RadTypeClass Type;
	WeaponTypeClass Weapon;

	World()
	{
		Type.Warhead = &Warhead;
		RadTypes.Items = {&Type};
		Weapon.RadType = &Type;
		RulesData = {};
		TheaterClass::Snow = false;
		Frame = 1;
	}

	~World() { RadSiteClass::Reset(); }

	static void Run(int frames)
	{
		for (int i = 0; i < frames; i++) {
			Frame++;
			RadSiteClass::Update_All();
		}
	}

	static double At(int x, int y)
	{
		double total = 0.0;
		for (CellRadLevel const & entry : Map[Cell(x, y)].RadLevels) {
			total += entry.Level;
		}
		return total;
	}
};


TEST_CASE_FIXTURE(World, "a new site irradiates the cells around it")
{
	RadSiteClass * site = RadSiteClass::Create_Instance(Cell(10, 10), 2, 500, &Weapon, nullptr);

	CHECK(site->Get_Rad_Level() == 500);
	CHECK(At(10, 10) == doctest::Approx(500));
	CHECK(At(11, 10) == doctest::Approx(300));
	CHECK(At(12, 10) == doctest::Approx(100));
	CHECK(At(13, 10) == 0.0);
	CHECK(At(12, 12) == 0.0);
	CHECK(Map[Cell(10, 10)].AttachedRadSites.size() == 1);
	CHECK(LightSourceClass::Alive == 1);
}


TEST_CASE_FIXTURE(World, "a site decays and leaves nothing behind")
{
	RadSiteClass::Create_Instance(Cell(10, 10), 2, 450, &Weapon, nullptr);

	Run(90);
	CHECK(At(10, 10) == doctest::Approx(360));

	Run(400);
	CHECK(RadSites.Count() == 0);
	CHECK(LightSourceClass::Alive == 0);
	CHECK(Map[Cell(10, 10)].AttachedRadSites.empty());
	for (int x = 8; x <= 12; x++) {
		CHECK(Map[Cell(x, 10)].RadLevels.empty());
	}
}


TEST_CASE_FIXTURE(World, "a second hit feeds the site, up to the maximum")
{
	RadSiteClass * site = RadSiteClass::Create_Instance(Cell(10, 10), 1, 400, &Weapon, nullptr);
	site->Add(Rad_Room(site->Get_Rad_Level(), 400, Type.Level_Max()));

	CHECK(RadSites.Count() == 1);
	CHECK(site->Get_Rad_Level() == 500);
	CHECK(At(10, 10) == doctest::Approx(500));
	CHECK(Map[Cell(10, 10)].RadLevels.size() == 1);
	CHECK(LightSourceClass::Alive == 1);
}


TEST_CASE_FIXTURE(World, "ground that moves does not leave entries behind")
{
	RadSiteClass * site = RadSiteClass::Create_Instance(Cell(10, 10), 2, 500, &Weapon, nullptr);
	Map[Cell(12, 10)].Height = 5000;
	delete site;

	CHECK(Map[Cell(12, 10)].RadLevels.empty());
	Map[Cell(12, 10)].Height = 0;
}


TEST_CASE_FIXTURE(World, "a site at the map edge stays inside it")
{
	RadSiteClass::Create_Instance(Cell(0, 0), 3, 500, &Weapon, nullptr);
	CHECK(At(0, 0) == doctest::Approx(500));
}


TEST_CASE_FIXTURE(World, "units take damage on the application frames")
{
	auto pSite =RadSiteClass::Create_Instance(Cell(10, 10), 0, 500, &Weapon, nullptr);
	FootClass unit;
	unit.Put(10, 10);

	Frame = 15;
	pSite->Damage_Foot(unit);
	CHECK(unit.Hits == 0);

	Frame = 16;
	pSite->Damage_Foot(unit);
	CHECK(unit.Taken == 100);

	unit.IsImmuneRad = true;
	pSite->Damage_Foot(unit);
	unit.IsImmuneRad = false;
	unit.Flying = true;
	pSite->Damage_Foot(unit);
	CHECK(unit.Hits == 1);
}


TEST_CASE_FIXTURE(World, "overlapping sites add up to the maximum")
{
	auto pSite1 = RadSiteClass::Create_Instance(Cell(10, 10), 0, 400, &Weapon, nullptr);
	auto pSite2 = RadSiteClass::Create_Instance(Cell(10, 10), 0, 400, &Weapon, nullptr);
	FootClass unit;
	unit.Put(10, 10);

	Frame = 16;
	pSite1->Damage_Foot(unit);
	CHECK(unit.Hits == 1);
	CHECK(unit.Taken == 100);
}


TEST_CASE_FIXTURE(World, "credit needs both RadHasOwner and RadHasInvoker")
{
	HouseClass house;
	FootClass shooter;
	shooter.House = &house;

	Type.HasInvoker = true;
	RadSiteClass * site = RadSiteClass::Create_Instance(Cell(10, 10), 0, 500, &Weapon, &shooter);
	CHECK(site->Get_Tech_Owner() == nullptr);

	Type.HasOwner = true;
	site = RadSiteClass::Create_Instance(Cell(10, 10), 0, 500, &Weapon, &shooter);
	CHECK(site->Get_Tech_Owner() == &shooter);
	CHECK(site->Owner_HouseClass() == &house);

	Weapon.IsRadNoOwner = true;
	site = RadSiteClass::Create_Instance(Cell(10, 10), 0, 500, &Weapon, &shooter);
	CHECK(site->Get_Tech_Owner() == nullptr);
}


TEST_CASE_FIXTURE(World, "the house scores kills after its shooter is gone")
{
	Type.HasInvoker = true;
	Type.HasOwner = true;
	HouseClass house;
	HouseClass enemy;
	enemy.HeapID = static_cast<HousesType>(1);
	FootClass shooter;
	shooter.House = &house;
	FootClass victim;
	victim.House = &enemy;
	victim.Strength = 50;
	victim.Put(10, 10);

	RadSiteClass * site = RadSiteClass::Create_Instance(Cell(10, 10), 0, 500, &Weapon, &shooter);
	site->Detach(&shooter, false);
	CHECK(site->Get_Tech_Owner() == &shooter);
	site->Detach(&shooter, true);
	CHECK(site->Get_Tech_Owner() == nullptr);

	Frame = 16;
	site->Damage_Foot(victim);
	CHECK(house.Stats.PointTotal == 100);
	CHECK(enemy.WhoLastHurtMe == house.HeapID);
}


TEST_CASE_FIXTURE(World, "buildings are hit no more often than the type allows")
{
	Type.BuildingDelay = 16;
	Type.BuildingMaxCount = 2;
	auto pSite = RadSiteClass::Create_Instance(Cell(11, 10), 0, 500, &Weapon, nullptr);
	BuildingClass building;
	building.Origin = Cell(10, 10);

	for (int i = 1; i <= 5; i++) {
		Frame = 16 * i;
		pSite->Damage_Building(building);
	}
	CHECK(building.Hits == 2);
	CHECK(building.Taken == 200);
}


TEST_CASE_FIXTURE(World, "snow turns the default glow")
{
	TheaterClass::Snow = true;
	RadSiteClass::Create_Instance(Cell(10, 10), 0, 500, &Weapon, nullptr);
	CHECK(LightSourceClass::Alive == 1);
	Run(600);
	CHECK(LightSourceClass::Alive == 0);
}
