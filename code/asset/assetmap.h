/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "asset/assetdecode.h"

#include <string>


// What the asset manager shows of a map: its description and the picture stored in it.
struct AssetMap
{
	std::string Name;
	std::string Author;
	std::string Theater;
	std::string Size;					// [Map] Size, as width x height.
	int Starts = 0;						// Start positions, waypoints 0 to 7.
	AssetDecode::Picture Preview;		// Empty when the map stores none.
	char const * Problem = nullptr;		// Why a stored picture could not be read.

	// Is the file a map, by its name or by sections only a map has?
	static bool Is_Map(std::string const & name, AssetDecode::View data);

	static AssetMap Read(AssetDecode::View data);
};
