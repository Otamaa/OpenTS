/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "drawerreport.h"

#include "_convert.h"
#include "convert.h"
#include "drawercache.h"
#include "unittype.h"
#include "vector.h"
#include "lightcon.h"
#include "scheme.h"


static std::string Users_Of(ConvertClass const * drawer)
{
	std::string users;
	auto const add = [&users](std::string const & name) {
		if (!users.empty()) {
			users += ", ";
		}
		users += name;
	};

	struct Global
	{
		char const * Name;
		ConvertClass const * Drawer;
	};
	Global const globals[] = {
		{"TerrainDrawer", TerrainDrawer},
		{"AnimDrawer", AnimDrawer},
		{"NormalDrawer", NormalDrawer},
		{"VoxelDrawer", VoxelDrawer},
		{"CameoDrawer", CameoDrawer},
		{"MouseDrawer", MouseDrawer},
		{"SidebarDrawer", SidebarDrawer},
		{"EightBitDrawer", EightBitDrawer},
	};
	for (Global const & global : globals) {
		if (global.Drawer == drawer) {
			add(global.Name);
		}
	}

	for (int index = 0; index < ColorSchemes.Count(); index++) {
		ColorScheme const * const scheme = ColorSchemes[index];
		if (scheme != nullptr && scheme->Converter == drawer) {
			add(std::string("scheme ") + (scheme->Name != nullptr ? scheme->Name : "?"));
		}
	}
	return(users);
}


std::vector<DrawerRecord> Collect_Drawer_Records(void)
{
	std::vector<DrawerRecord> records;

	for (int index = 0; index < ConvertClass::Drawers.Count(); index++) {
		ConvertClass const * const drawer = ConvertClass::Drawers[index];
		LightConvertClass const * const light = dynamic_cast<LightConvertClass const *>(drawer);

		DrawerRecord record;
		record.Address = drawer;
		record.Lit = light != nullptr;
		record.Users = Users_Of(drawer);
		record.BytesPerPixel = drawer->Bytes_Per_Pixel();
		record.Levels = drawer->Alpha_Levels();
		record.TableBytes = static_cast<std::size_t>(record.Levels) * PaletteClass::COLOR_COUNT * record.BytesPerPixel;
		record.Blitters = drawer->Has_Blitters();

		if (auto const holding = Drawer_Cache().Find_Holding(drawer)) {
			record.Owner = "drawer cache";
			record.Holders = holding->Holders;
			record.ArtID = holding->Art;
			record.Art = Drawer_Cache().Stored_Palette(holding->Art);
		} else if (auto const palette = TileDrawers.Palette_Of(drawer)) {
			record.Owner = "tile drawers";
			record.Holders = 1;
			record.ArtID = *palette;
		} else {
			record.Owner = "unmanaged";
		}

		if (light != nullptr) {
			record.Art = &light->Art_Palette();
			record.Red = light->NormalRedTint;
			record.Green = light->NormalGreenTint;
			record.Blue = light->NormalBlueTint;
			record.IonLighting = light->UseIonLighting;
			record.CellReferences = light->ReferenceCount;
			record.TintedColors = PaletteClass::COLOR_COUNT;
			if (bool const * const mask = light->Tint_Mask()) {
				record.TintedColors = 0;
				for (int color = 0; color < PaletteClass::COLOR_COUNT; color++) {
					record.TintedColors += mask[color] ? 1 : 0;
				}
			}
		}

		records.push_back(std::move(record));
	}
	return(records);
}
