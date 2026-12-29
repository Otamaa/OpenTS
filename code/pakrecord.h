/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Native .otspak archive support.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#pragma once

#include "pakfile.h"

#include <string>
#include <vector>


//----------------------------------------------------------------------------
// The paks a game was saved with, kept in the save's field table. A field a
// reader does not know is ignored, so this needs no save format or version
// change: older saves simply carry no record.
//
// The text is a "1" line, then a name, a tab and a version for each pak.
//----------------------------------------------------------------------------
struct PakRecord
{
	// A field of the table holds 64 KiB.
	static constexpr std::size_t LIMIT = 60000;

	static std::string Describe(std::vector<PakInfoStruct> const & paks);

	// One line for each difference. Empty if they match or there is no record.
	static std::vector<std::string> Compare(std::string const & record, std::vector<PakInfoStruct> const & paks);
};
