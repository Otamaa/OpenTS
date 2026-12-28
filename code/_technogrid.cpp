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

#include "_technogrid.h"

#include "coord.h"
#include "dbgprint.h"
#include "globals.h"
#include "techno.h"

#include <algorithm>
#include <cassert>
#include <cstdlib>


SpatialGridClass<TechnoClass> TechnoGrid;


#ifdef _DEBUG
// Catches a position written without going through Set_Coord.
static void Verify_Near(Coord const & center, int radius, std::vector<TechnoClass *> const & found)
{
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass * const techno = Technos[index];
		Coord const coord = techno->PositionCoord;

		bool const inside = std::abs(coord.X - center.X) <= radius && std::abs(coord.Y - center.Y) <= radius;
		if (inside && std::find(found.begin(), found.end(), techno) == found.end()) {
			DebugString("GRID: techno %d is missing from its bucket.\n", techno->Fetch_ID());
			assert(false);
		}
	}
}
#endif


void Technos_Near(Coord const & center, int radius, std::vector<TechnoClass *> & found)
{
	// Distances are truncated to whole leptons, so one more is still in range.
	TechnoGrid.Query(center.X, center.Y, radius + 1, found);

#ifdef _DEBUG
	Verify_Near(center, radius, found);
#endif
}
