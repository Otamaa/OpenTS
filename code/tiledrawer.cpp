/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "tiledrawer.h"

#include "_convert.h"
#include "_palette.h"
#include "_surface.h"
#include "drawercache.h"
#include "isotype.h"
#include "lightcalc.h"
#include "lightcon.h"

#include <cassert>


TileDrawerSetClass::TileDrawerSetClass(void) = default;


TileDrawerSetClass::~TileDrawerSetClass(void) = default;


LightConvertClass * TileDrawerSetClass::Default(void)
{
	return(Find_Or_Make(NORMAL_LIGHT, NORMAL_LIGHT, NORMAL_LIGHT));
}


LightConvertClass * TileDrawerSetClass::Find_Or_Make(int red_tint, int green_tint, int blue_tint, PaletteID palette)
{
	if (VisibleSurface == NULL) {
		return(nullptr);
	}

	Clamp_Tile_RGB(red_tint, green_tint, blue_tint);

	Key const key(palette, red_tint, green_tint, blue_tint);
	auto const found = Drawers.find(key);
	if (found != Drawers.end()) {
		return(found->second.get());
	}

	PaletteClass const * art = &IsoTilePalette;
	if (palette != PaletteID::NONE) {
		art = Drawer_Cache().Stored_Palette(palette);
		assert(art != nullptr);
	}

	// Only the first drawer builds its blitters now. The rest build them if something asks.
	bool const blitters_created = !Drawers.empty();

	auto drawer = std::make_unique<LightConvertClass>(*art, GamePalette, *VisibleSurface, red_tint, green_tint, blue_tint, blitters_created);
	LightConvertClass * result = drawer.get();
	Drawers.emplace(key, std::move(drawer));
	return(result);
}


LightConvertClass * TileDrawerSetClass::With_Palette(LightConvertClass * lit, PaletteID palette)
{
	if (lit == nullptr || palette == PaletteID::NONE) {
		return(lit);
	}
	return(Find_Or_Make(lit->NormalRedTint, lit->NormalGreenTint, lit->NormalBlueTint, palette));
}


std::optional<PaletteID> TileDrawerSetClass::Palette_Of(ConvertClass const * drawer) const
{
	for (auto const & [key, owned] : Drawers) {
		if (owned.get() == drawer) {
			return(std::get<0>(key));
		}
	}
	return(std::nullopt);
}


void TileDrawerSetClass::Clear(void)
{
	Drawers.clear();
}
