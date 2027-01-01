/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "drawercache.h"

#include "asset/assetref.h"
#include "convert.h"
#include "dbgprint.h"
#include "ion.h"
#include "lightcon.h"
#include "surface.h"

#include <algorithm>
#include <cassert>


DrawerCacheClass::DrawerCacheClass(void) = default;


DrawerCacheClass::~DrawerCacheClass(void) = default;


DrawerCacheClass::Key DrawerCacheClass::Make_Key(PaletteClass const & art, PaletteClass const & screen, Surface const & surface, int intensity_levels)
{
	return Key{Palettes.Intern(art), Palettes.Intern(screen), surface.Bytes_Per_Pixel(), std::max(intensity_levels, 1), false, nullptr};
}


ConvertClass * DrawerCacheClass::Acquire(PaletteClass const & art, PaletteClass const & screen, Surface const & surface, int intensity_levels)
{
	Key const key = Make_Key(art, screen, surface, intensity_levels);

	for (Entry & entry : Entries) {
		if (entry.Identity == key) {
			entry.References++;
			DebugString("Drawer cache: sharing a converter, %d holders.\n", entry.References);
			return(entry.Drawer.get());
		}
	}

	auto drawer = std::make_unique<ConvertClass>(*Palettes.Get(key.Art), *Palettes.Get(key.Screen), surface, key.IntensityLevels);
	ConvertClass * result = drawer.get();
	Entries.push_back(Entry{key, std::move(drawer), 1});
	return(result);
}


LightConvertClass * DrawerCacheClass::Acquire_Light(PaletteClass const & art, PaletteClass const & screen, Surface const & surface, int red_tint, int green_tint, int blue_tint, bool * tint_mask, int intensity_levels)
{
	Key key = Make_Key(art, screen, surface, intensity_levels);
	key.Lit = true;
	key.TintMask = tint_mask;

	red_tint = std::clamp(red_tint, 0, 2000);
	green_tint = std::clamp(green_tint, 0, 2000);
	blue_tint = std::clamp(blue_tint, 0, 2000);

	// A converter built during an ion storm carries the storm tint, so only one in the same
	// state as a new converter would be can be shared.
	bool const storm = IonStormClass::Is_Ion_Storm_Active();

	for (Entry & entry : Entries) {
		if (entry.Identity == key) {
			LightConvertClass * light = static_cast<LightConvertClass *>(entry.Drawer.get());
			if (light->NormalRedTint == red_tint && light->NormalGreenTint == green_tint && light->NormalBlueTint == blue_tint && light->UseIonLighting == storm) {
				entry.References++;
				DebugString("Drawer cache: sharing a light converter, %d holders.\n", entry.References);
				return(light);
			}
		}
	}

	// The converter keeps a reference to the art palette, so it gets the stored copy.
	auto drawer = std::make_unique<LightConvertClass>(*Palettes.Get(key.Art), *Palettes.Get(key.Screen), surface, red_tint, green_tint, blue_tint, false, tint_mask, key.IntensityLevels);
	LightConvertClass * result = drawer.get();
	Entries.push_back(Entry{key, std::move(drawer), 1});
	return(result);
}


void DrawerCacheClass::Release(ConvertClass * drawer)
{
	if (drawer == nullptr) {
		return;
	}

	auto const entry = std::ranges::find_if(Entries, [drawer](Entry const & item) { return(item.Drawer.get() == drawer); });
	assert(entry != Entries.end());

	if (entry != Entries.end() && --entry->References == 0) {
		Entries.erase(entry);
	}
}


std::optional<DrawerCacheClass::Holding> DrawerCacheClass::Find_Holding(ConvertClass const * drawer) const
{
	for (Entry const & entry : Entries) {
		if (entry.Drawer.get() == drawer) {
			return(Holding{entry.References, entry.Identity.Art, entry.Identity.Screen});
		}
	}
	return(std::nullopt);
}


DrawerCacheClass & Drawer_Cache(void)
{
	static DrawerCacheClass * const cache = new DrawerCacheClass;
	return(*cache);
}


bool Load_Art_Palette(char const * name, PaletteClass & palette)
{
	AssetRef<PaletteClass> const source(name);

	if (!source.Copy_To(palette)) {
		return(false);
	}

	for (int index = 0; index < PaletteClass::COLOR_COUNT; index++) {
		palette[index] = RGBClass(
				static_cast<unsigned char>(palette[index].Get_Red() << 2),
				static_cast<unsigned char>(palette[index].Get_Green() << 2),
				static_cast<unsigned char>(palette[index].Get_Blue() << 2));
	}
	return(true);
}
