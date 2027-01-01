/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "palettestore.h"

#include <cstddef>
#include <string>
#include <vector>


// A snapshot of one live converter, for display. The palette pointer is only good until the
// next converter is created or destroyed.
struct DrawerRecord
{
	void const * Address = nullptr;
	bool Lit = false;
	std::string Owner;				// Which container frees it.
	std::string Users;				// The named globals and color schemes pointing at it.
	int Holders = 0;				// Cache references; 1 for a tile drawer.
	PaletteID ArtID = PaletteID::NONE;
	PaletteClass const * Art = nullptr;
	int BytesPerPixel = 0;
	int Levels = 0;
	std::size_t TableBytes = 0;		// The translation table alone.
	bool Blitters = false;

	// Light converters only.
	int Red = 0;
	int Green = 0;
	int Blue = 0;
	bool IonLighting = false;
	int CellReferences = 0;
	int TintedColors = 0;
};


// Every converter alive now, whoever made it. Main thread only.
std::vector<DrawerRecord> Collect_Drawer_Records(void);
