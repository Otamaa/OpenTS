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
#include <cstddef>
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
	std::vector<std::uint8_t> Alpha;		// One byte a pixel, only for RGBA.
	std::array<std::uint8_t, 768> Palette = {};
	std::array<bool, 256> Clear = {};		// Palette entries that tRNS makes invisible.
};


//----------------------------------------------------------------------------
// Reads PNG art, and lays indexed frames out as shape data so that the shape
// drawer does not change.
//
// SHP frames must be indexed PNGs: the indices are kept as they are, so house
// colours and theater palettes work. Index 0 is transparent.
//----------------------------------------------------------------------------
struct PngArt
{
	static constexpr int MAX_SIDE = 2048;

	// Fills bytes with the named file. False if there is none.
	using ReaderType = bool (*)(char const * name, std::vector<std::uint8_t> & bytes);

	// The name ahead of ".png", or empty. The engine appends its own extension to
	// art names, so MYICON.PNG.SHP is a request for MYICON.
	static std::string Stem(char const * name)
	{
		std::string text = (name != nullptr) ? name : "";
		for (char & letter : text) {
			if (letter >= 'a' && letter <= 'z') {
				letter = static_cast<char>(letter - 'a' + 'A');
			}
		}

		std::size_t const at = text.find(".PNG");
		if (at == std::string::npos || (at + 4 != text.size() && text[at + 4] != '.')) {
			return(std::string());
		}
		text.resize(at);
		return(text);
	}

	// Shape data from STEM_0000.PNG and on, or else from STEM.PNG.
	static bool Shape_From_Files(std::string const & stem, ReaderType read, std::vector<std::uint8_t> & shp, std::string & reason);

	// Reads 8 bit RGB and RGBA, and 1 to 8 bit indexed. Not interlaced.
	static bool Decode(std::span<std::uint8_t const> file, PngImageStruct & image, std::string & reason);

	// The frames must all be indexed and of one size.
	static bool To_Shp(std::span<PngImageStruct const> frames, std::vector<std::uint8_t> & shp, std::string & reason);
};
