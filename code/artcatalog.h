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

#include "bsurface.h"
#include "palette.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>


// A loaded picture, shared by everything showing it. Treat it as read only.
struct ArtPictureStruct
{
	std::unique_ptr<BSurface> Pixels;		// 8 bit indexed or 16 bit.
	std::vector<std::uint8_t> Alpha;		// Empty when every pixel is solid.
	PaletteClass Palette;					// For an 8 bit picture.

	Rect Get_Rect(void) const {return(Pixels->Get_Rect());}

	// Draws source into dest, scaling if the sizes differ. Without alpha this is
	// Surface::Blit_From. With alpha, pixels are blended into a 16 bit surface.
	void Blit(Surface & dest, Rect const & destrect, Rect const & sourcerect) const;
};


// One thing the catalogue built, or failed to build, for the asset manager.
struct ArtReportStruct
{
	std::string Name;
	std::string Source;		// Pak file name, "loose", "mix", "several" or empty.
	std::string Reason;		// Why it failed. Empty when it was built.
	bool IsShape = false;
	int Width = 0;
	int Height = 0;
	int Frames = 0;			// Shapes only.
	int Bits = 0;			// Pictures only.
	std::size_t Bytes = 0;
	long Users = 0;			// Pictures only. Shape pointers cannot be counted.
};


//----------------------------------------------------------------------------
// The one place that builds art and hands it out. It creates and shares. The
// existing drawing functions draw.
//
// Nothing here is saved. A save holds art names, and loading asks again.
// Call it on the game thread.
//----------------------------------------------------------------------------
struct ArtCatalog
{
	// Shape data for a .PNG art name, or null. The engine keeps raw pointers to
	// shapes, so they last until the program ends.
	static void const * Shape(char const * name);

	// A .PNG or .PCX picture, or null. Shared while anything holds it, then
	// freed, since a later MIX may carry other art under the same name.
	static std::shared_ptr<ArtPictureStruct const> Picture(char const * name);

	// Every shape built or failed, and every picture that is held or failed.
	static std::vector<ArtReportStruct> Report(void);

	// A copy of a built shape's data, empty if there is none under the name.
	static std::vector<std::uint8_t> Shape_Data(std::string const & name);
};
