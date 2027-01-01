/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "asset/assetexport.h"

#include <doctest/doctest.h>

#include <array>
#include <fstream>


TEST_CASE("an asset is written under its source, and a hostile name stays inside")
{
	std::filesystem::path const root = std::filesystem::temp_directory_path() / "opents-assetexport";
	std::filesystem::remove_all(root);
	std::array<unsigned char, 3> const bytes = {1, 0, 255};

	auto const written = Export_Asset(root, "CONQUER.MIX", "UNIT.PAL", bytes);
	REQUIRE(written.has_value());
	CHECK(*written == root / "Exports" / "CONQUER.MIX" / "UNIT.PAL");
	CHECK(std::filesystem::file_size(*written) == bytes.size());

	auto const hostile = Export_Asset(root, "..", "../../escape.txt", bytes);
	REQUIRE(hostile.has_value());
	CHECK(hostile->parent_path() == root / "Exports" / "_");

	std::filesystem::remove_all(root);
}
