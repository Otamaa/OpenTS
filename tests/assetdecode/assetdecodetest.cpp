/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "asset/assetdecode.h"

#include <doctest/doctest.h>


static void Put(std::vector<unsigned char> & data, size_t at, std::int32_t value)
{
	std::memcpy(data.data() + at, &value, sizeof(value));
}


// One 48 by 24 sub-tile of color 7.
static std::vector<unsigned char> One_Tile(void)
{
	std::vector<unsigned char> data(20 + 52 + 576, 0);
	Put(data, 0, 1);
	Put(data, 4, 1);
	Put(data, 8, 48);
	Put(data, 12, 24);
	Put(data, 16, 20);
	std::fill(data.begin() + 72, data.end(), 7);
	return(data);
}


TEST_CASE("a tile set decodes to its diamond")
{
	AssetDecode::Palette const grey = AssetDecode::Grey_Palette();
	AssetDecode::Picture const picture = AssetDecode::Tmp(One_Tile(), grey);

	REQUIRE(picture.Width == 48);
	REQUIRE(picture.Height == 24);		// The diamond leaves the last row empty.
	CHECK(std::ranges::count(picture.Pixels, grey[7]) == 576);
	CHECK(picture.Pixels[0] == 0);
	CHECK(picture.Pixels[22] == grey[7]);
	CHECK(picture.Pixels[(size_t)11 * 48] == grey[7]);
}


TEST_CASE("a cut short or foreign file is not a tile set")
{
	AssetDecode::TmpSet set;
	std::vector<unsigned char> data = One_Tile();
	data.pop_back();
	CHECK_FALSE(AssetDecode::Tmp_Parse(data, set));

	data = One_Tile();
	Put(data, 16, -1);
	CHECK_FALSE(AssetDecode::Tmp_Parse(data, set));
	CHECK_FALSE(AssetDecode::Tmp_Parse(std::vector<unsigned char>(768, 0), set));
}


TEST_CASE("an HVA gives its sections and transforms")
{
	std::vector<unsigned char> data(24 + 16 + 2 * 48, 0);
	Put(data, 16, 2);
	Put(data, 20, 1);
	std::memcpy(data.data() + 24, "TURRET", 6);
	float const moved = 5.0f;
	std::memcpy(data.data() + 40 + 48 + 3 * 4, &moved, sizeof(moved));

	AssetDecode::Hva hva;
	REQUIRE(AssetDecode::Hva_Parse(data, hva));
	CHECK(AssetDecode::Is_Hva(data));
	CHECK(hva.Frames == 2);
	CHECK(hva.Sections == std::vector<std::string>{ "TURRET" });
	CHECK(hva.Matrix(1, 0)[3] == moved);

	data.pop_back();
	CHECK_FALSE(AssetDecode::Hva_Parse(data, hva));
}
