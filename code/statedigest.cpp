/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Design follows EA's Command & Conquer Generals Zero Hour source.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#include "always.h"

#include "statedigest.h"

#include "_script.h"
#include "_vanim.h"
#include "_warhead.h"
#include "_weapon.h"
#include "aircraft.h"
#include "airctype.h"
#include "aitrig.h"
#include "anim.h"
#include "animtype.h"
#include "armortype.h"
#include "blight.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "cell.h"
#include "crc.h"
#include "empulse.h"
#include "parasite.h"
#include "radsite.h"
#include "radtype.h"
#include "slavemgr.h"
#include "factory.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "light.h"
#include "map.h"
#include "objheaps.hh"
#include "overtype.h"
#include "particle.h"
#include "partsys.h"
#include "psystype.h"
#include "ptype.h"
#include "savestream.h"
#include "script.h"
#include "side.h"
#include "smudtype.h"
#include "super.h"
#include "suprtype.h"
#include "swizzle.h"
#include "tag.h"
#include "tagtype.h"
#include "taction.h"
#include "taskforc.h"
#include "team.h"
#include "teamtype.h"
#include "terrain.h"
#include "terrtype.h"
#include "tevent.h"
#include "tiberium.h"
#include "trigger.h"
#include "trigtype.h"
#include "tube.h"
#include "unit.h"
#include "unittype.h"
#include "vanim.h"
#include "vanimtype.h"
#include "warhead.h"
#include "weapon.h"
#include "wavetype.h"
#include "veintype.h"

#include <vector>


// Above every number the swizzler hands out in first-met order.
static constexpr SwizzleIDType OBJECT_IDENTITY = 0x80000000;
static constexpr SwizzleIDType CELL_IDENTITY = 0xC0000000;
static constexpr SwizzleIDType OUTSIDE_CELL_IDENTITY = 0xFFFFFFFF;


// Gives every pointer target an identity that does not depend on which record
// mentions it first, so one changed pointer changes one line.
static void Assign_Identities(void)
{
	Swizzler.Begin_Save();

	SwizzleIDType next = OBJECT_IDENTITY;

#define ASSIGN_HEAP(VECTOR) \
	for (int index = 0; index < VECTOR.Count(); index++) { \
		Swizzler.Assign_ID(static_cast<AbstractClass const *>(VECTOR[index]), next++); \
	}
	OBJECT_HEAP_LIST(ASSIGN_HEAP)
#undef ASSIGN_HEAP

	for (std::size_t index = 0; index < Map.Array.size(); index++) {
		if (Map.Array[index] != NULL) {
			Swizzler.Assign_ID(Map.Array[index], CELL_IDENTITY + static_cast<SwizzleIDType>(index));
		}
	}
	Swizzler.Assign_ID(&BlubCell, OUTSIDE_CELL_IDENTITY);
}


static void Print_Record(FILE * file, char const * heap, int index, AbstractClass & object)
{
	std::vector<unsigned char> buffer;
	SaveStreamClass stream(buffer, SaveStreamClass::MODE_SAVE);

	if (!object.Save(stream, false)) {
		fprintf(file, "%s %d id %d: not serialized\n", heap, index, object.Fetch_ID());
		return;
	}

	CRCEngine crc;
	crc(buffer.data(), static_cast<int>(buffer.size()));
	fprintf(file, "%s %d id %d: %08X (%u bytes)\n", heap, index, object.Fetch_ID(), static_cast<unsigned int>(crc()), static_cast<unsigned int>(buffer.size()));
}


void StateDigest::Print(FILE * file)
{
	Assign_Identities();

#define PRINT_HEAP(VECTOR) \
	for (int index = 0; index < VECTOR.Count(); index++) { \
		Print_Record(file, #VECTOR, index, *VECTOR[index]); \
	}
	OBJECT_HEAP_LIST(PRINT_HEAP)
#undef PRINT_HEAP

	for (std::size_t index = 0; index < Map.Array.size(); index++) {
		if (Map.Array[index] != NULL) {
			Print_Record(file, "Cell", static_cast<int>(index), *Map.Array[index]);
		}
	}
}
