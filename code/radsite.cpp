/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "radsite.h"

#include "_map.h"
#include "_rules.h"
#include "anim.h"
#include "building.h"
#include "builtype.h"
#include "classids.h"
#include "combat.h"
#include "crc.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "light.h"
#include "mouse.h"
#include "radmath.h"
#include "radtype.h"
#include "rules.h"
#include "savestream.h"
#include "scenario.h"
#include "techtype.h"
#include "theater.h"
#include "tracker.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>

RadSiteClass::RadSiteClass(void) :
	BASECLASS(),
	RadLevelTimer(),
	RadLightTimer(),
	LightSource(NULL),
	BaseCell(CELL_NONE),
	Spread(0),
	SpreadInLeptons(0),
	RadLevel(0),
	LevelSteps(1),
	Intensity(0),
	TintRed(0),
	TintGreen(0),
	TintBlue(0),
	IntensitySteps(1),
	IntensityDecrement(0),
	RadDuration(0),
	RadTimeLeft(0),
	CreationFrame(0),
	Type(NULL),
	Weapon(NULL),
	TechOwner(NULL),
	HouseOwner(NULL),
	IsNoOwner(true)
{
	RadSites.Add(this);
	ObjectPtrTracker.Add(this);
	HousePtrTracker.Add(this);
}


RadSiteClass::~RadSiteClass(void)
{
	if (Map.Is_Valid(BaseCell)) {
		Deactivate();
		Map[BaseCell].Remove_Rad_Site(this);
	}
	if (GameActive) {
		delete LightSource;
	}
	LightSource = NULL;

	Detach_This_From_All(this, true);
	HousePtrTracker.Delete(this);
	ObjectPtrTracker.Delete(this);
	RadSites.Delete(this);
}


RadSiteClass * RadSiteClass::Create_Instance(Cell cell, int spread, int amount, WeaponTypeClass const * weapon, TechnoClass * shooter)
{
	RadSiteClass * site = new RadSiteClass;
	site->Create_ID();

	site->Weapon = weapon;
	if (weapon != NULL) {
		site->Type = weapon->RadType;
		site->IsNoOwner = weapon->IsRadNoOwner;
	}
	if (site->Type == NULL) {
		site->Type = RadTypeClass::Default_Type();
	}

	if (shooter != NULL && site->Type->Has_Invoker() && !site->IsNoOwner && site->Type->Has_Owner()) {
		site->HouseOwner = shooter->Owner_HouseClass();
		site->TechOwner = shooter;
	}

	site->CreationFrame = Frame;
	site->Set_Base_Cell(cell);
	Map[cell].Add_Rad_Site(site);
	site->Set_Spread(spread);
	site->Set_Rad_Level(amount);
	site->Activate();
	return(site);
}


void RadSiteClass::Set_Spread(int spread)
{
	Spread = std::max(spread, 0);
	SpreadInLeptons = Spread * CELL_LEPTON + CELL_LEPTON / 2;
}


void RadSiteClass::Set_Rad_Level(int amount)
{
	RadLevel = std::clamp(amount, 0, std::max(Type->Level_Max(), 0));
	RadDuration = Rad_Duration(RadLevel, Type->Duration_Multiple());
	RadTimeLeft = RadDuration;
}


int RadSiteClass::Get_Rad_Level(void) const
{
	return(Rad_Remaining(RadLevel, RadTimeLeft, RadDuration));
}


void RadSiteClass::Add(int amount)
{
	Deactivate();
	Set_Rad_Level(Get_Rad_Level() + amount);
	Activate();
	CreationFrame = Frame;
}


void RadSiteClass::Activate(void)
{
	int const leveldelay = std::max(Type->Level_Delay(), 1);
	int const lightdelay = std::max(Type->Light_Delay(), 1);
	RadLevelTimer = leveldelay;
	RadLightTimer = lightdelay;
	LevelSteps = Rad_Steps(RadDuration, leveldelay);
	IntensitySteps = Rad_Steps(RadDuration, lightdelay);

	RGBClass const color = Type->Rad_Color();
	int red = color.Get_Red();
	int const green = color.Get_Green();
	int blue = color.Get_Blue();

	// On snow the vanilla glow also takes red and blue away. A type with its own color keeps it.
	//if (!Type->Has_Own_Color() && TheaterClass::As_Reference(Scen->Theater).IsIceGrowth) {
	//	red = -128;
	//	blue = -128;
	//}

	Intensity = Rad_Light_Intensity(RadLevel, Type->Light_Factor());
	IntensityDecrement = Intensity / IntensitySteps;
	TintRed = Rad_Tint(red, NORMAL_LIGHT, Type->Tint_Factor());
	TintGreen = Rad_Tint(green, NORMAL_LIGHT, Type->Tint_Factor());
	TintBlue = Rad_Tint(blue, NORMAL_LIGHT, Type->Tint_Factor());

	if (LightSource == NULL) {
		LightSource = new LightSourceClass(Center_Coord(), SpreadInLeptons, Intensity, TintRed, TintGreen, TintBlue);
		LightSource->Enable(true);
	} else {
		LightSource->Intensity = Intensity;
		LightSource->RedTint = TintRed;
		LightSource->GreenTint = TintGreen;
		LightSource->BlueTint = TintBlue;
		LightSource->Visibility = SpreadInLeptons;
		LightSource->Recalculate_Affected_Cells(true);
	}

	Radiate();
}


/// <summary>
/// Calls back for every cell of the square around the base cell, with what the site gives it.
/// </summary>
template<typename Func>
void For_Each_Cell(RadSiteClass* site, Func && callback)
{
	int const spread = site->Get_Spread();
	Cell const basecell = site->Get_Base_Cell();
	for (int y = -spread; y <= spread; y++) {
		for (int x = -spread; x <= spread; x++) {
			Cell const cell = basecell + Cell(x, y);

			if (cell.X < 0 || cell.X >= MAP_CELL_W || cell.Y < 0 || cell.Y >= MAP_CELL_H || !Map.Is_Valid(cell)) {
				continue;
			}
			callback(site, Map[cell], site->Get_Rad_Level_At(cell));
		}
	}
}


double RadSiteClass::Get_Rad_Level_At(Cell cell) const
{
	int const distance = Map[BaseCell].Center_Coord().Distance_To(Map[cell].Center_Coord());
	return(Rad_Amount(distance, SpreadInLeptons, RadLevel));
}


void RadSiteClass::Radiate(void)
{
	For_Each_Cell(this, [](RadSiteClass* site, CellClass & cell, double amount) {
		if (amount > 0.0) {
			cell.RadLevel_Increase(site, amount);
		}
	});
}


void RadSiteClass::Deactivate(void)
{
	// Every cell, not only those in range now: ground that changed height since may have left range.
	For_Each_Cell(this, [](RadSiteClass* site, CellClass & cell, double) {
		cell.RadLevel_Remove(site);
	});
}


void RadSiteClass::Decrease_Radiation(void)
{
	For_Each_Cell(this, [](RadSiteClass* site, CellClass & cell, double amount) {
		if (amount <= 0) amount = 1;

		cell.RadLevel_Decrease(site, amount / site->LevelSteps);
	});
}


void RadSiteClass::Decrease_Light(void)
{
	if (LightSource == NULL) {
		return;
	}
	LightSource->Intensity -= IntensityDecrement;
	LightSource->RedTint = Rad_Remaining(TintRed, RadTimeLeft, RadDuration);
	LightSource->GreenTint = Rad_Remaining(TintGreen, RadTimeLeft, RadDuration);
	LightSource->BlueTint = Rad_Remaining(TintBlue, RadTimeLeft, RadDuration);
	LightSource->Recalculate_Affected_Cells(true);
}


void RadSiteClass::AI(void)
{
	RadTimeLeft--;

	if (RadLevelTimer == 0) {
		Decrease_Radiation();
		RadLevelTimer = std::max(Type->Level_Delay(), 1);
	}

	if (RadLightTimer == 0) {
		Decrease_Light();
		RadLightTimer = std::max(Type->Light_Delay(), 1);
	}

	if (RadTimeLeft <= 0 || RadLevel <= 0) {
		delete this;
	}

	For_Each_Cell(this, [&](RadSiteClass* site, CellClass & cell, double radiationAmount) {
		if (auto pObj = cell.Cell_Techno({}, cell.Is_Bridge_Here(), site->TechOwner)) {
			if (pObj->IsActive) {
				if (auto pFoot = dynamic_cast<FootClass *>(pObj))
					site->Damage_Foot(*pFoot);
				else if (auto pBld = dynamic_cast<BuildingClass *>(pObj))
					site->Damage_Building(*pBld);
			}
		}
	});
}


void RadSiteClass::Update_All(void)
{
	for (int i = RadSites.Count() - 1; i >= 0; i--) {
		RadSites[i]->AI();
	}
}


void RadSiteClass::Reset(void)
{
	while (RadSites.Count()) {
		delete RadSites[0];
	}
}


HousesType RadSiteClass::Owner(void) const
{
	return(HouseOwner != NULL ? HouseOwner->HeapID : HOUSE_NONE);
}


Coord RadSiteClass::Center_Coord(void) const
{
	Coord coord = Map[BaseCell].Center_Coord();
	if (Map[BaseCell].IsUnderBridge) {
		coord.Z += BRIDGE_LEPTON_HEIGHT;
	}
	return(coord);
}


RadSiteClass::DamagingState RadSiteClass::Apply_Radiation_Damage(TechnoClass & target, int damage)
{
	WarheadTypeClass const * warhead = Type->Warhead_Type();
	if (!target.IsActive || target.IsInLimbo || target.Strength <= 0 || target.IsSinking) {
		return(DamagingState::Dead);
	}
	if (warhead == NULL || damage <= 0) {
		return(DamagingState::Ignore);
	}

	TechnoClass * const source = TechOwner;
	HouseClass * const owner = source != NULL ? source->Owner_HouseClass() : HouseOwner;

	// With no shooter left, the warhead's rule for allies has to be applied by house.
	if (source == NULL && owner != NULL && !warhead->IsAffectsAllies && owner->Is_Ally(target.Owner_HouseClass())) {
		return(DamagingState::Ignore);
	}

	HouseClass * const victim = target.Owner_HouseClass();
	RTTIType const rtti = target.Fetch_RTTI();
	int const type = target.TClass->Fetch_Heap_ID();
	int const points = target.TClass->Cost_Of(victim);

	if (Type->Detonates()) {
		Coord const coord = target.Center_Coord();
		AnimTypeClass const * anim = Combat_Anim(damage, warhead, Map[coord].Land_Type(), coord);
		if (anim != NULL) {
			new AnimClass(anim, coord);
		}
		Explosion_Damage(coord, damage, source, warhead);
	} else {
		target.Take_Damage(damage, 0, warhead, source);
	}

	bool const dead = !target.IsActive || target.Strength <= 0;

	// A house without a living shooter still scores the kill.
	if (dead && source == NULL && owner != NULL && victim != NULL && !victim->Is_Ally(owner)) {
		victim->WhoLastHurtMe = owner->HeapID;
		owner->Stats.PointTotal += points;
		owner->Stats.Destroyed[House_Slot(victim)][rtti].Increment(type);
	}

	return(dead ? DamagingState::Dead : DamagingState::Continue);
}


static bool Can_Be_Irradiated(TechnoClass const & techno)
{
	return(techno.IsActive && !techno.IsInLimbo && techno.Strength > 0 && !techno.Class_Of()->IsImmune && !techno.Is_Radiation_Immune());
}


/// <summary>
/// Sites of one type add up, no higher than the type's maximum, and the strongest of them
/// gets the credit.
/// </summary>
void RadSiteClass::Damage_Foot(FootClass & foot)
{
	if (!Can_Be_Irradiated(foot) || foot.IsSinking || foot.In_Air() || foot.Locomotion == NULL || foot.In_Which_Layer() == LAYER_UNDERGROUND) {
		return;
	}

	RadTypeClass const * type = this->Type;
	int const delay = Rule->IsUseGlobalRadApplicationDelay ? type->Application_Delay() : Rule->RadApplicationDelay;
	if (delay <= 0 || Frame % delay != 0) {
		return;
	}

	double total = 0.0;
	double strongest = 0.0;
	RadSiteClass * site = NULL;
	for (CellRadLevel const & entry : Map[foot.Center_Coord().As_Cell()].Get_Rad_Levels()) {
		if (entry.Site->Type == type) {
			total += entry.Level;
			if (entry.Level > strongest) {
				strongest = entry.Level;
				site = entry.Site;
			}
		}
	}
	if (site == NULL) {
		return;
	}

	total = std::min(total, static_cast<double>(type->Level_Max()));
	site->Apply_Radiation_Damage(foot, Rad_Damage(total, type->Level_Factor()));
}


bool RadSiteClass::Count_Building_Hit(BuildingClass * building)
{
	int const limit = Type->Building_Damage_Max_Count();
	if (limit <= 0) {
		return(true);
	}

	auto const found = std::find(HitBuildings.begin(), HitBuildings.end(), building);
	if (found == HitBuildings.end()) {
		HitBuildings.push_back(building);
		HitCounts.push_back(1);
		return(true);
	}

	int & count = HitCounts[found - HitBuildings.begin()];
	if (count >= limit) {
		return(false);
	}
	count++;
	return(true);
}


/// <summary>
/// Each site hits a building once, with the level on the foundation cell that has the most,
/// and no more often than its type allows.
/// </summary>
void RadSiteClass::Damage_Building(BuildingClass & building)
{
	if (!Can_Be_Irradiated(building) || building.Class->IsInvisibleInGame) {
		return;
	}

	RadTypeClass const * type = this->Type;
	int const delay = Rule->IsUseGlobalRadApplicationDelay ? type->Building_Application_Delay()
		: Rule->RadBuildingApplicationDelay;

	if (delay <= 0 || Frame % delay != 0) {
		return;
	}

	Cell const origin = building.Get_Cell();
	double level = 0.0;
	for (Cell const * offset = building.Occupy_List(); *offset != REFRESH_EOL; offset++) {
		level = std::max(level, Map[origin + *offset].Get_Site_Rad_Level(this));
	}

	int const damage = Rad_Damage(level, type->Level_Factor());
	if (damage > 0 && type->Warhead_Type() != NULL && this->Count_Building_Hit(&building)) {
		this->Apply_Radiation_Damage(building, damage);
	}
}


void RadSiteClass::Detach(AbstractClass const * target, bool all)
{
	// Cloaking and the like don't end the shooter's credit or a building's hit count.
	if (!all) {
		return;
	}

	if (TechOwner == target) {
		TechOwner = NULL;
	}
	if (HouseOwner == target) {
		HouseOwner = NULL;
	}

	for (size_t i = 0; i < HitBuildings.size(); i++) {
		if (HitBuildings[i] == target) {
			HitBuildings.erase(HitBuildings.begin() + i);
			HitCounts.erase(HitCounts.begin() + i);
			break;
		}
	}
}


void RadSiteClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(BaseCell.X);
	crc(BaseCell.Y);
	crc(Spread);
	crc(RadLevel);
	crc(RadDuration);
	crc(RadTimeLeft);
	crc(CreationFrame);
	if (Type != NULL) crc(Type->HeapID);
	if (TechOwner != NULL) crc(TechOwner->Fetch_ID());
	crc((int)Owner());
	crc(IsNoOwner);
	for (int count : HitCounts) {
		crc(count);
	}
}


ClassID RadSiteClass::Class_ID(void) const
{
	return(ClassID_RadSiteClass);
}


void RadSiteClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(RadLevelTimer);
	stream.Serialize(RadLightTimer);
	stream.Serialize(LightSource);
	stream.Serialize(BaseCell);
	stream.Serialize(Spread);
	stream.Serialize(SpreadInLeptons);
	stream.Serialize(RadLevel);
	stream.Serialize(LevelSteps);
	stream.Serialize(Intensity);
	stream.Serialize(TintRed);
	stream.Serialize(TintGreen);
	stream.Serialize(TintBlue);
	stream.Serialize(IntensitySteps);
	stream.Serialize(IntensityDecrement);
	stream.Serialize(RadDuration);
	stream.Serialize(RadTimeLeft);
	stream.Serialize(CreationFrame);
	stream.Serialize(Type);
	stream.Serialize(Weapon);
	stream.Serialize(TechOwner);
	stream.Serialize(HouseOwner);
	stream.Serialize(IsNoOwner);
	stream.Serialize(HitBuildings);
	stream.Serialize(HitCounts);
}
