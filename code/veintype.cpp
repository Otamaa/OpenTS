/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "veintype.h"

#include "_mixfile.h"
#include "_rules.h"
#include "ccini.h"
#include "findmake.h"
#include "mixfile.h"
#include "ptype.h"
#include "rules.h"
#include "savestream.h"
#include "terrtype.h"
#include "theater.h"
#include "tracker.h"
#include "vein.h"
#include "warhead.h"

#include <cstdio>

DynamicVectorClass<VeinholeTypeClass *> VeinholeTypes;


VeinholeTypeClass::VeinholeTypeClass(char const * ininame) :
	BASECLASS(ininame),
	HeapID(0),
	TerrainType(NULL),
	Warhead(NULL),
	GasParticle(NULL),
	Image(),
	MaxGrowth(-1),
	GrowthRate(-1),
	ShrinkRate(-1),
	VeinDamage(-1),
	Color(-1),
	IsRandomMapAllowed(true),
	CachedImage(NULL),
	CachedTheater(-1)
{
	HeapID = VeinholeTypes.Count();
	VeinholeTypes.Add(this);
	AbstractTypePtrTracker.Add(this);
}


VeinholeTypeClass::~VeinholeTypeClass(void)
{
	// A scenario is torn down with its types going before its veinholes.
	for (VeinholeMonsterClass * monster : VeinholeMonsterClass::VeinholeMonsters) {
		if (monster->Type == this) {
			monster->Type = NULL;
		}
	}

	Detach_This_From_All(this);
	AbstractTypePtrTracker.Delete(this);
	VeinholeTypes.Delete(this);
}


bool VeinholeTypeClass::Read_INI(CCINIClass const & ini)
{
	if (BASECLASS::Read_INI(ini)) {
		TerrainType = TGet_Class<TerrainTypeClass const>(ini, IniName, "TerrainType", TerrainType);
		Warhead = TGet_Class<WarheadTypeClass const>(ini, IniName, "Warhead", Warhead);
		GasParticle = TGet_Class<ParticleTypeClass>(ini, IniName, "GasParticle", GasParticle);
		ini.Get_String(IniName, "Image", Image);
		MaxGrowth = ini.Get_Int(IniName, "MaxGrowth", MaxGrowth);
		GrowthRate = ini.Get_Int(IniName, "GrowthRate", GrowthRate);
		ShrinkRate = ini.Get_Int(IniName, "ShrinkRate", ShrinkRate);
		VeinDamage = ini.Get_Int(IniName, "Damage", VeinDamage);
		// Get_Scheme_Index reads the default scheme's name, so -1 cannot be passed to it.
		if (ini.Is_Present(IniName, "Color")) {
			Color = ini.Get_Scheme_Index(IniName, "Color", Color >= 0 ? Color : 0);
		}
		IsRandomMapAllowed = ini.Get_Bool(IniName, "RandomMapAllowed", IsRandomMapAllowed);
		CachedTheater = -1;
		return(true);
	}
	return(false);
}


VeinholeTypeClass * VeinholeTypeClass::Find_Or_Make(char const * name)
{
	return(TFind_Or_Make<VeinholeTypeClass>(name, VeinholeTypes));
}


VeinholeTypeClass * VeinholeTypeClass::From_Name(char const * name)
{
	for (int index = 0; index < VeinholeTypes.Count(); index++) {
		if (stricmp(VeinholeTypes[index]->IniName, name) == 0) {
			return(VeinholeTypes[index]);
		}
	}
	return(NULL);
}


VeinholeTypeClass * VeinholeTypeClass::Default(void)
{
	if (VeinholeTypes.Count() == 0) {
		return(new VeinholeTypeClass("Veinhole"));
	}
	return(VeinholeTypes[0]);
}


TerrainTypeClass const * VeinholeTypeClass::Terrain_Type(void) const
{
	return(TerrainType != NULL ? TerrainType : Rule->VeinholeTypeClass);
}


WarheadTypeClass const * VeinholeTypeClass::Attack_Warhead(void) const
{
	return(Warhead != NULL ? Warhead : Rule->VeinholeWarhead);
}


int VeinholeTypeClass::Max_Growth(void) const
{
	return(MaxGrowth >= 0 ? MaxGrowth : Rule->MaxVeinholeGrowth);
}


int VeinholeTypeClass::Growth_Rate(void) const
{
	return(GrowthRate >= 0 ? GrowthRate : Rule->VeinholeGrowthRate);
}


int VeinholeTypeClass::Shrink_Rate(void) const
{
	return(ShrinkRate >= 0 ? ShrinkRate : Rule->VeinholeShrinkRate);
}


int VeinholeTypeClass::Damage(void) const
{
	return(VeinDamage >= 0 ? VeinDamage : Rule->VeinDamage);
}


void const * VeinholeTypeClass::Image_Data(TheaterType theater) const
{
	if (Image.c_str()[0] == '\0') {
		return(NULL);
	}

	if (CachedTheater != (int)theater) {
		char buffer[64];
		snprintf(buffer, sizeof(buffer), "%s.%s", Image.c_str(), TheaterClass::As_Reference(theater).Suffix.c_str());
		CachedImage = MixFileClass::Retrieve(buffer);
		CachedTheater = (int)theater;
	}
	return(CachedImage);
}


ClassID VeinholeTypeClass::Class_ID(void) const
{
	return(ClassID_VeinholeTypeClass);
}


void VeinholeTypeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(HeapID);
	stream.Serialize(TerrainType);
	stream.Serialize(Warhead);
	stream.Serialize(GasParticle);
	stream.Serialize(Image);
	stream.Serialize(MaxGrowth);
	stream.Serialize(GrowthRate);
	stream.Serialize(ShrinkRate);
	stream.Serialize(VeinDamage);
	stream.Serialize(Color);
	stream.Serialize(IsRandomMapAllowed);
	// CachedImage, CachedTheater -- looked up again on the first draw.
}


void VeinholeTypeClass::Detach(AbstractClass const * target, bool all)
{
	if (TerrainType == target) {
		TerrainType = NULL;
	}
	if (Warhead == target) {
		Warhead = NULL;
	}
	if (GasParticle == target) {
		GasParticle = NULL;
	}
}


void VeinholeTypeClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(HeapID);
	if (TerrainType != NULL) crc(TerrainType->Fetch_ID());
	if (Warhead != NULL) crc(Warhead->Fetch_ID());
	if (GasParticle != NULL) crc(GasParticle->Fetch_ID());
	crc(MaxGrowth);
	crc(GrowthRate);
	crc(ShrinkRate);
	crc(VeinDamage);
	crc(Color);
	crc(IsRandomMapAllowed);
}
