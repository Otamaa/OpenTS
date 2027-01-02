/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <vector>

class RadSiteClass;

// What one radiation site gives one cell.
struct CellRadLevel
{
	RadSiteClass * Site = nullptr;
	double Level = 0.0;

	template<typename S>
	void Serialize(S & stream)
	{
		stream.Serialize(Site);
		stream.Serialize(Level);
	}
};


inline void Rad_Level_Increase(std::vector<CellRadLevel> & levels, RadSiteClass * site, double amount)
{
	for (CellRadLevel & entry : levels) {
		if (entry.Site == site) {
			entry.Level += amount;
			return;
		}
	}
	levels.push_back({site, amount});
}


inline void Rad_Level_Decrease(std::vector<CellRadLevel> & levels, RadSiteClass * site, double amount)
{
	for (CellRadLevel & entry : levels) {
		if (entry.Site == site) {
			entry.Level = std::max(entry.Level - amount, 0.0);
			return;
		}
	}
}


inline void Rad_Level_Remove(std::vector<CellRadLevel> & levels, RadSiteClass * site)
{
	std::erase_if(levels, [site](CellRadLevel const & entry) { return entry.Site == site; });
}


[[nodiscard]] inline double Rad_Site_Level(std::vector<CellRadLevel> const & levels, RadSiteClass const * site)
{
	for (CellRadLevel const & entry : levels) {
		if (entry.Site == site) {
			return(entry.Level);
		}
	}
	return(0.0);
}
