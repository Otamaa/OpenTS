/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Holds how a dead veinhole's cells pass to living ones. Needs no game data.

#include "veinspread.h"

#include "doctest/doctest.h"

#include <string>


/*
 * One row of cells: a letter is an heir's cell, '#' is an orphaned cell and '.' is bare
 * ground that joins nothing.
 */
static std::string Spread_Row(std::string row)
{
	std::vector<VeinSpreadClass::SeedType> seeds;
	for (int i = 0; i < (int)row.size(); i++) {
		if (row[i] >= 'A' && row[i] <= 'Z') {
			seeds.push_back({i, row[i] - 'A'});
		}
	}

	auto neighbors = [&](int cell, auto visit) {
		if (cell > 0) visit(cell - 1);
		if (cell + 1 < (int)row.size()) visit(cell + 1);
	};
	auto is_orphan = [&](int cell) { return(row[cell] == '#'); };
	auto claim = [&](int cell, int heir) { row[cell] = (char)('A' + heir); };

	VeinSpreadClass::Take_Over(seeds, neighbors, is_orphan, claim);
	return(row);
}


TEST_CASE("an heir takes the whole patch joined to it")
{
	CHECK(Spread_Row("A####") == "AAAAA");
}


TEST_CASE("a patch that does not touch an heir is left orphaned")
{
	CHECK(Spread_Row("A#.##") == "AA.##");
}


TEST_CASE("two heirs split a patch where their spreads meet")
{
	CHECK(Spread_Row("A####B") == "AAABBB");
}


TEST_CASE("with no heir nothing changes")
{
	CHECK(Spread_Row("###") == "###");
}
