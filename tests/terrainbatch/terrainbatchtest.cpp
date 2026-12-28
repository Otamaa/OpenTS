/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Holds how TerrainBatchClass packs ground images. Needs no game data and no renderer.

#include "terrainbatch.h"

#include "doctest/doctest.h"

#include <cstdint>
#include <vector>


static std::uint16_t const Table[256] = {};


TEST_CASE("an image is stored once and drawn each time it is added")
{
	std::vector<std::uint8_t> const diamond(576, 5);
	TerrainBatchClass batch;
	batch.Clear();

	CHECK(batch.Add({diamond.data(), nullptr, 0, 0, true}, 0, 0, 100, Table));
	std::uint32_t const version = batch.Atlas_Version();
	CHECK(batch.Add({diamond.data(), nullptr, 0, 0, true}, 48, 0, 100, Table));

	CHECK(batch.Atlas_Version() == version);
	CHECK(batch.Vertices().size() == 12);
	CHECK(batch.Palette().size() == 256);
}


TEST_CASE("a diamond covers its rows only")
{
	std::vector<std::uint8_t> const diamond(576, 5);
	TerrainBatchClass batch;
	batch.Clear();
	batch.Add({diamond.data(), nullptr, 0, 0, true}, 0, 0, 100, Table);

	CHECK(batch.Atlas()[21] == 0);
	CHECK(batch.Atlas()[22] != 0);
	CHECK(batch.Atlas()[25] != 0);
	CHECK(batch.Atlas()[26] == 0);
}
