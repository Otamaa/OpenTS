/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "palettestore.h"

#include <doctest/doctest.h>


TEST_CASE("equal palettes share one stored copy")
{
	PaletteStoreClass store;
	PaletteClass first(RGBClass(1, 2, 3));
	PaletteClass const second(RGBClass(1, 2, 3));

	PaletteID const id = store.Intern(first);

	CHECK(id != PaletteID::NONE);
	CHECK(store.Intern(second) == id);
	CHECK(store.Count() == 1);
}


TEST_CASE("one changed color makes a different palette")
{
	PaletteStoreClass store;
	PaletteClass palette(RGBClass(1, 2, 3));
	PaletteID const before = store.Intern(palette);

	palette[255] = RGBClass(1, 2, 4);

	CHECK(store.Find(palette) == PaletteID::NONE);
	CHECK(store.Intern(palette) != before);
	CHECK(store.Count() == 2);
}


TEST_CASE("a stored palette keeps its address and colors")
{
	PaletteStoreClass store;
	PaletteClass source(RGBClass(9, 9, 9));
	PaletteID const id = store.Intern(source);
	PaletteClass const * const stored = store.Get(id);

	source[0] = RGBClass(0, 0, 0);
	for (int value = 0; value < 200; value++) {
		store.Intern(PaletteClass(RGBClass(static_cast<unsigned char>(value), 0, 0)));
	}

	CHECK(store.Get(id) == stored);
	CHECK((*stored)[0] == RGBClass(9, 9, 9));
}


TEST_CASE("an unknown ID gives no palette")
{
	PaletteStoreClass const store;

	CHECK(store.Get(PaletteID::NONE) == nullptr);
	CHECK(store.Get(static_cast<PaletteID>(1)) == nullptr);
}
