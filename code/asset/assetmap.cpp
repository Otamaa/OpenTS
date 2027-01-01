/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The stored picture is read as MapPreviewClass::Read_INI reads it. The map file types follow
// SessionClass::Read_Scenario_Descriptions in https://github.com/gibbo101/ra2-decomp.

#include "always.h"

#include "asset/assetmap.h"

#include "ini.h"
#include "lzostraw.h"
#include "rect.h"
#include "xstraw.h"

#include <algorithm>
#include <vector>


bool AssetMap::Is_Map(std::string const & name, AssetDecode::View data)
{
	static char const * const extensions[] = { ".MAP", ".MPR", ".YRM", ".SED" };
	if (std::ranges::any_of(extensions, [&](char const * extension) { return(name.ends_with(extension)); })) {
		return(true);
	}

	// A map from a mix may only be known as an INI file.
	if (!name.ends_with(".INI")) {
		return(false);
	}
	std::string_view const text(reinterpret_cast<char const *>(data.data()), data.size());
	return(text.find("[PreviewPack]") != std::string_view::npos || text.find("[IsoMapPack5]") != std::string_view::npos);
}


// Unpacks the picture: base64 in [PreviewPack], then LZO blocks, then three bytes a pixel.
static void Read_Picture(INIClass const & ini, AssetMap & map)
{
	Rect const rect = ini.Get_Rect("Preview", "Size", Rect(0, 0, 0, 0));
	if (ini.Entry_Count("PreviewPack") == 0) {
		return;
	}
	if (rect.Width <= 0 || rect.Height <= 0 || rect.Width > AssetDecode::MAX_SIDE || rect.Height > AssetDecode::MAX_SIDE) {
		map.Problem = "[Preview] gives no usable size.";
		return;
	}

	size_t const pixels = (size_t)rect.Width * rect.Height;
	std::vector<unsigned char> rgb(pixels * 3);

	// Room for data that LZO could not make smaller, with the block headers.
	std::vector<unsigned char> packed(rgb.size() + rgb.size() / 8 + 1024);
	int const length = ini.Get_UUBlock("PreviewPack", packed.data(), (int)packed.size());

	BufferStraw source(packed.data(), length);
	LZOStraw unpack(LZOStraw::DECOMPRESS);
	unpack.Get_From(&source);
	if (length <= 0 || unpack.Get(rgb.data(), (int)rgb.size()) != (int)rgb.size()) {
		map.Problem = "The preview picture is damaged.";
		return;
	}

	map.Preview.Width = rect.Width;
	map.Preview.Height = rect.Height;
	map.Preview.Pixels.resize(pixels);
	for (size_t index = 0; index < pixels; index++) {
		map.Preview.Pixels[index] = AssetDecode::Rgb(rgb[index * 3], rgb[index * 3 + 1], rgb[index * 3 + 2]);
	}
}


AssetMap AssetMap::Read(AssetDecode::View data)
{
	AssetMap map;

	INIClass ini;
	BufferStraw source(const_cast<unsigned char *>(data.data()), (int)data.size());
	ini.Load(source);

	map.Name = ini.Get_String("Basic", "Name");
	map.Author = ini.Get_String("Basic", "Author");
	map.Theater = ini.Get_String("Map", "Theater");

	Rect const size = ini.Get_Rect("Map", "Size", Rect(0, 0, 0, 0));
	if (size.Width > 0 && size.Height > 0) {
		map.Size = std::to_string(size.Width) + " x " + std::to_string(size.Height);
	}

	for (int index = 0; index < 8; index++) {
		if (ini.Is_Present("Waypoints", std::to_string(index).c_str())) {
			map.Starts++;
		}
	}

	Read_Picture(ini, map);
	return(map);
}
