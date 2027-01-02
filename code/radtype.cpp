/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "radtype.h"

#include "_rules.h"
#include "ccini.h"
#include "classids.h"
#include "crc.h"
#include "findmake.h"
#include "rules.h"
#include "savestream.h"
#include "tracker.h"
#include "warhead.h"

DynamicVectorClass<RadTypeClass *> RadTypes;


RadTypeClass::RadTypeClass(char const * ininame) :
	BASECLASS(ininame),
	HeapID(RadTypes.Count()),
	Warhead(NULL)
{
	RadTypes.Add(this);
	AbstractTypePtrTracker.Add(this);
}


RadTypeClass::~RadTypeClass()
{
	AbstractTypePtrTracker.Delete(this);
	RadTypes.Delete(this);
}


RadTypeClass * RadTypeClass::Find_Or_Make(char const * name)
{
	return(TFind_Or_Make<RadTypeClass>(name, RadTypes));
}


RadTypeClass * RadTypeClass::Default_Type(void)
{
	return(Find_Or_Make("Radiation"));
}


template<class T>
static void Read_Optional(CCINIClass const & ini, char const * section, char const * key, std::optional<T> & value, T fallback)
{
	if (!ini.Is_Present(section, key)) {
		return;
	}
	if constexpr (std::is_same_v<T, bool>) {
		value = ini.Get_Bool(section, key, value.value_or(fallback));
	} else if constexpr (std::is_same_v<T, int>) {
		value = ini.Get_Int(section, key, value.value_or(fallback));
	} else if constexpr (std::is_same_v<T, double>) {
		value = ini.Get_Float(section, key, value.value_or(fallback));
	} else {
		value = ini.Get_RGBClass(section, key, value.value_or(fallback));
	}
}


bool RadTypeClass::Read_INI(CCINIClass const & ini)
{
	if (!BASECLASS::Read_INI(ini)) {
		return(false);
	}

	Warhead = TGet_Class(ini, IniName, "RadSiteWarhead", Warhead);
	Read_Optional(ini, IniName, "RadSiteWarhead.Detonate", IsDetonate, Detonates());
	// [Radiation] is also the default type's section, and its color is the shared one.
	if (stricmp(IniName, "Radiation") != 0) {
		Read_Optional(ini, IniName, "RadColor", Color, Rad_Color());
	}
	Read_Optional(ini, IniName, "RadDurationMultiple", DurationMultiple, Duration_Multiple());
	Read_Optional(ini, IniName, "RadApplicationDelay", ApplicationDelay, Application_Delay());
	Read_Optional(ini, IniName, "RadApplicationDelay.Building", BuildingApplicationDelay, Building_Application_Delay());
	Read_Optional(ini, IniName, "RadBuildingDamageMaxCount", BuildingDamageMaxCount, Building_Damage_Max_Count());
	Read_Optional(ini, IniName, "RadLevelMax", LevelMax, Level_Max());
	Read_Optional(ini, IniName, "RadLevelDelay", LevelDelay, Level_Delay());
	Read_Optional(ini, IniName, "RadLightDelay", LightDelay, Light_Delay());
	Read_Optional(ini, IniName, "RadLevelFactor", LevelFactor, Level_Factor());
	Read_Optional(ini, IniName, "RadLightFactor", LightFactor, Light_Factor());
	Read_Optional(ini, IniName, "RadTintFactor", TintFactor, Tint_Factor());
	Read_Optional(ini, IniName, "RadHasInvoker", IsHasInvoker, Has_Invoker());
	Read_Optional(ini, IniName, "RadHasOwner", IsHasOwner, Has_Owner());
	return(true);
}


WarheadTypeClass const * RadTypeClass::Warhead_Type(void) const
{
	return(Warhead != NULL ? Warhead : Rule->RadSiteWarhead);
}


bool RadTypeClass::Detonates(void) const { return(IsDetonate.value_or(Rule->IsRadDetonate)); }
RGBClass RadTypeClass::Rad_Color(void) const { return(Color.value_or(Rule->RadColor)); }
int RadTypeClass::Duration_Multiple(void) const { return(DurationMultiple.value_or(Rule->RadDurationMultiple)); }
int RadTypeClass::Application_Delay(void) const { return(ApplicationDelay.value_or(Rule->RadApplicationDelay)); }
int RadTypeClass::Building_Application_Delay(void) const { return(BuildingApplicationDelay.value_or(Rule->RadBuildingApplicationDelay)); }
int RadTypeClass::Building_Damage_Max_Count(void) const { return(BuildingDamageMaxCount.value_or(Rule->RadBuildingDamageMaxCount)); }
int RadTypeClass::Level_Max(void) const { return(LevelMax.value_or(Rule->RadLevelMax)); }
int RadTypeClass::Level_Delay(void) const { return(LevelDelay.value_or(Rule->RadLevelDelay)); }
int RadTypeClass::Light_Delay(void) const { return(LightDelay.value_or(Rule->RadLightDelay)); }
double RadTypeClass::Level_Factor(void) const { return(LevelFactor.value_or(Rule->RadLevelFactor)); }
double RadTypeClass::Light_Factor(void) const { return(LightFactor.value_or(Rule->RadLightFactor)); }
double RadTypeClass::Tint_Factor(void) const { return(TintFactor.value_or(Rule->RadTintFactor)); }
bool RadTypeClass::Has_Invoker(void) const { return(IsHasInvoker.value_or(Rule->IsRadHasInvoker)); }
bool RadTypeClass::Has_Owner(void) const { return(IsHasOwner.value_or(Rule->IsRadHasOwner)); }


void RadTypeClass::Detach(AbstractClass const * target, bool)
{
	if (Warhead == target) {
		Warhead = NULL;
	}
}


void RadTypeClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(HeapID);
	if (Warhead_Type() != NULL) crc(Warhead_Type()->Fetch_ID());
	crc(Detonates());
	RGBClass const color = Rad_Color();
	crc((int)color.Get_Red());
	crc((int)color.Get_Green());
	crc((int)color.Get_Blue());
	crc(Duration_Multiple());
	crc(Application_Delay());
	crc(Building_Application_Delay());
	crc(Building_Damage_Max_Count());
	crc(Level_Max());
	crc(Level_Delay());
	crc(Light_Delay());
	crc(Level_Factor());
	crc(Light_Factor());
	crc(Tint_Factor());
	crc(Has_Invoker());
	crc(Has_Owner());
}


ClassID RadTypeClass::Class_ID(void) const
{
	return(ClassID_RadTypeClass);
}


void RadTypeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(HeapID);
	stream.Serialize(Warhead);
	stream.Serialize(IsDetonate);
	stream.Serialize(Color);
	stream.Serialize(DurationMultiple);
	stream.Serialize(ApplicationDelay);
	stream.Serialize(BuildingApplicationDelay);
	stream.Serialize(BuildingDamageMaxCount);
	stream.Serialize(LevelMax);
	stream.Serialize(LevelDelay);
	stream.Serialize(LightDelay);
	stream.Serialize(LevelFactor);
	stream.Serialize(LightFactor);
	stream.Serialize(TintFactor);
	stream.Serialize(IsHasInvoker);
	stream.Serialize(IsHasOwner);
}
