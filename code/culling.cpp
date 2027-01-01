/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "culling.h"

#include "_rules.h"
#include "ccini.h"
#include "ccrand.h"
#include "crc.h"
#include "rules.h"
#include "savestream.h"
#include "techno.h"
#include "techtype.h"

#include <cstdio>
#include <cstring>


static int Rank_Of(TechnoClass const & source)
{
	if (source.Veterancy.Is_Elite()) return(CullingData::ELITE);
	if (source.Veterancy.Is_Veteran()) return(CullingData::VETERAN);
	return(CullingData::ROOKIE);
}


static int Target_Flag(TechnoClass const & target)
{
	switch (target.Fetch_RTTI()) {
		case RTTI_INFANTRY:	return(CullingData::TARGET_INFANTRY);
		case RTTI_UNIT:		return(CullingData::TARGET_UNITS);
		case RTTI_AIRCRAFT:	return(CullingData::TARGET_AIRCRAFT);
		case RTTI_BUILDING:	return(CullingData::TARGET_BUILDINGS);
		default:			return(0);
	}
}


static bool Is_Weak_Enough(TechnoClass const & target, int limit)
{
	double const ratio = (double)target.Strength / (double)target.Techno_Type_Class()->MaxStrength;
	if (limit > 0) {
		return(ratio * 100.0 <= limit);
	}
	return(ratio <= (limit == 0 ? Rule->ConditionRed : Rule->ConditionYellow));
}


bool CullingData::Applies(TechnoClass const & source, TechnoClass const & target) const
{
	if (!IsEnabled || target.Techno_Type_Class()->IsImmuneToCulling || target.Has_Ability(ABILITY_CULLINGIMMUNE)) {
		return(false);
	}
	if ((Targets & Target_Flag(target)) == 0) {
		return(false);
	}

	int const rank = Rank_Of(source);
	if (!Is_Weak_Enough(target, BelowHealth[rank])) {
		return(false);
	}
	return(Chance[rank] < 0 || Random_Pick(0, 99) < Chance[rank]);
}


static int Parse_Targets(char const * text)
{
	int flags = 0;
	if (strstr(text, "infantry") != nullptr) flags |= CullingData::TARGET_INFANTRY;
	if (strstr(text, "units") != nullptr) flags |= CullingData::TARGET_UNITS;
	if (strstr(text, "aircraft") != nullptr) flags |= CullingData::TARGET_AIRCRAFT;
	if (strstr(text, "buildings") != nullptr) flags |= CullingData::TARGET_BUILDINGS;
	return(flags != 0 ? flags : CullingData::TARGET_ALL);
}


void CullingData::Read_INI(CCINIClass const & ini, char const * section)
{
	IsEnabled = ini.Get_Bool(section, "Culling", IsEnabled);

	// The untagged key sets every rank, and a rank's own key then overrides it.
	static char const * const _prefixes[RANK_COUNT] = { "Regular.", "Veteran.", "Elite." };
	for (int rank = 0; rank < RANK_COUNT; rank++) {
		BelowHealth[rank] = ini.Get_Int(section, "Culling.BelowHealth", BelowHealth[rank]);
		Chance[rank] = ini.Get_Int(section, "Culling.Chance", Chance[rank]);

		char key[48];
		std::snprintf(key, sizeof(key), "Culling.%sBelowHealth", _prefixes[rank]);
		BelowHealth[rank] = ini.Get_Int(section, key, BelowHealth[rank]);
		std::snprintf(key, sizeof(key), "Culling.%sChance", _prefixes[rank]);
		Chance[rank] = ini.Get_Int(section, key, Chance[rank]);
	}

	char buffer[128];
	if (ini.Get_String(section, "Culling.Target", "", buffer, sizeof(buffer)) > 0) {
		Targets = Parse_Targets(buffer);
	}
}


void CullingData::Serialize(SaveStreamClass & stream)
{
	stream.Serialize(IsEnabled);
	stream.Serialize(BelowHealth);
	stream.Serialize(Chance);
	stream.Serialize(Targets);
}


void CullingData::Compute_CRC(CRCEngine & crc) const
{
	crc(IsEnabled);
	for (int rank = 0; rank < RANK_COUNT; rank++) {
		crc(BelowHealth[rank]);
		crc(Chance[rank]);
	}
	crc(Targets);
}
