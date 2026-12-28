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

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>


// A decoded PNG. One byte per pixel when indexed, otherwise red, green, blue.
struct PngImageStruct
{
	int Width = 0;
	int Height = 0;
	bool Indexed = false;
	std::vector<std::uint8_t> Pixels;
	std::array<std::uint8_t, 768> Palette = {};
	std::array<bool, 256> Clear = {};		// Palette entries that tRNS makes invisible.
};


//----------------------------------------------------------------------------
// Turns PNG art into the layouts the engine already draws, so that the renderer
// does not change.
//
// SHP frames must be indexed PNGs: the indices are kept as they are, so house
// colours and theater palettes work. Index 0 is transparent. PCX output keeps
// an indexed PNG indexed and writes an RGB or RGBA one as 24 bit, without alpha.
//----------------------------------------------------------------------------
struct PngArt
{
	static constexpr int MAX_SIDE = 2048;

	// Reads 8 bit RGB and RGBA, and 1 to 8 bit indexed. Not interlaced.
	static bool Decode(std::span<std::uint8_t const> file, PngImageStruct & image, std::string & reason);

	static std::vector<std::uint8_t> To_Pcx(PngImageStruct const & image);

	// The frames must all be indexed and of one size.
	static bool To_Shp(std::span<PngImageStruct const> frames, std::vector<std::uint8_t> & shp, std::string & reason);
};
