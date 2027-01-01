/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <array>

class CCINIClass;
class CRCEngine;
class SaveStreamClass;
class TechnoClass;


// Instant kill of a weakened target. A warhead feature that any weapon can use.
struct CullingData
{
	enum Rank { ROOKIE, VETERAN, ELITE, RANK_COUNT };

	enum TargetFlags {
		TARGET_INFANTRY = 1 << 0,
		TARGET_UNITS = 1 << 1,
		TARGET_AIRCRAFT = 1 << 2,
		TARGET_BUILDINGS = 1 << 3,
		TARGET_ALL = TARGET_INFANTRY | TARGET_UNITS | TARGET_AIRCRAFT | TARGET_BUILDINGS
	};

	bool IsEnabled = false;

	// A positive value is a health percentage. 0 means red health, -1 yellow or worse.
	std::array<int, RANK_COUNT> BelowHealth{ 0, 0, -1 };
	std::array<int, RANK_COUNT> Chance{ -1, -1, -1 };	// Percent. Negative is always.
	int Targets = TARGET_ALL;

	// Rolls the scenario random number when a chance is set.
	bool Applies(TechnoClass const & source, TechnoClass const & target) const;

	void Read_INI(CCINIClass const & ini, char const * section);
	void Serialize(SaveStreamClass & stream);
	void Compute_CRC(CRCEngine & crc) const;
};
