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

#include <map>
#include <memory>
#include <optional>
#include <tuple>

class ConvertClass;
class LightConvertClass;


// Owns every lit tile drawer of the current theater, one for each palette and tint in use.
// PaletteID::NONE stands for the theater's own tile palette. Main thread only.
class TileDrawerSetClass
{
	public:
		TileDrawerSetClass(void);
		~TileDrawerSetClass(void);
		TileDrawerSetClass(TileDrawerSetClass const &) = delete;
		TileDrawerSetClass & operator = (TileDrawerSetClass const &) = delete;

		// The untinted theater drawer. Null if there is no visible surface yet.
		LightConvertClass * Default(void);

		// The drawer for a palette at a tint, built on first use. Null if there is no visible surface.
		LightConvertClass * Find_Or_Make(int red_tint, int green_tint, int blue_tint, PaletteID palette = PaletteID::NONE);

		// The drawer with the same tint as the given one, but drawing through another palette.
		// Returns the given drawer for PaletteID::NONE.
		LightConvertClass * With_Palette(LightConvertClass * lit, PaletteID palette);

		// The action may draw, and so add drawers, while the walk is in progress.
		template<class Action>
		void For_Each(Action && action)
		{
			for (auto & [key, drawer] : Drawers) {
				action(*drawer);
			}
		}

		// Destroys every drawer. No pointer handed out before may be used afterwards.
		void Clear(void);

		// The palette the drawer was built for, or empty if the set does not own it.
		std::optional<PaletteID> Palette_Of(ConvertClass const * drawer) const;

		int Count(void) const { return(static_cast<int>(Drawers.size())); }

	private:
		using Key = std::tuple<PaletteID, int, int, int>;

		std::map<Key, std::unique_ptr<LightConvertClass>> Drawers;
};
