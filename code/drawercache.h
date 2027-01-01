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

#include <memory>
#include <optional>
#include <vector>

class ConvertClass;
class LightConvertClass;
class Surface;


// Owns the shared converters. Equal requests return the same object, and every Acquire must be
// matched by one Release in place of delete. Main thread only.
//
// A light converter is shared too, so Apply_Tint on it changes what every holder draws.
class DrawerCacheClass
{
	public:
		DrawerCacheClass(void);
		~DrawerCacheClass(void);
		DrawerCacheClass(DrawerCacheClass const &) = delete;
		DrawerCacheClass & operator = (DrawerCacheClass const &) = delete;

		ConvertClass * Acquire(PaletteClass const & art, PaletteClass const & screen, Surface const & surface, int intensity_levels = 1);

		// The tint mask is compared by address and must outlive the converter. Null tints every color.
		LightConvertClass * Acquire_Light(PaletteClass const & art, PaletteClass const & screen, Surface const & surface, int red_tint, int green_tint, int blue_tint, bool * tint_mask, int intensity_levels);

		// Destroys the converter when its last holder releases it. Null is ignored.
		void Release(ConvertClass * drawer);

		struct Holding
		{
			int Holders;
			PaletteID Art;
			PaletteID Screen;
		};

		// Empty if the cache does not own the converter.
		std::optional<Holding> Find_Holding(ConvertClass const * drawer) const;

		// Stored palettes live as long as the cache, so an ID never goes stale.
		PaletteID Intern_Palette(PaletteClass const & palette) { return(Palettes.Intern(palette)); }
		PaletteClass const * Stored_Palette(PaletteID id) const { return(Palettes.Get(id)); }

	private:
		struct Key
		{
			PaletteID Art;
			PaletteID Screen;
			int BytesPerPixel;
			int IntensityLevels;
			bool Lit;
			bool const * TintMask;

			bool operator == (Key const &) const = default;
		};

		struct Entry
		{
			Key Identity;
			std::unique_ptr<ConvertClass> Drawer;
			int References;
		};

		Key Make_Key(PaletteClass const & art, PaletteClass const & screen, Surface const & surface, int intensity_levels);

		PaletteStoreClass Palettes;
		std::vector<Entry> Entries;
};


// The cache the game's converters come from. It is never destroyed, so a Release during
// program exit is safe.
DrawerCacheClass & Drawer_Cache(void);

// Reads a palette file from the mounted archives and widens its six bit colors to eight.
// Returns false, leaving the palette unchanged, if no archive holds the name.
bool Load_Art_Palette(char const * name, PaletteClass & palette);
