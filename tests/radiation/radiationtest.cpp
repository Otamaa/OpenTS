/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Tests the radiation formulas: how long a site lasts, how its level decays and falls off
// with distance, what a second hit adds, and the damage and light that follow.
//
// Needs no game data.

#include "radmath.h"

#include "doctest/doctest.h"

#include <climits>


TEST_CASE("duration and steps follow the level")
{
	CHECK(Rad_Duration(500, 1) == 500);
	CHECK(Rad_Duration(100, 13) == 1300);
	CHECK(Rad_Duration(-5, 13) == 0);
	CHECK(Rad_Duration(100, -1) == 0);
	CHECK(Rad_Duration(INT_MAX, 2) == INT_MAX);

	CHECK(Rad_Steps(450, 90) == 5);
	// Never zero, so nothing divides by it.
	CHECK(Rad_Steps(10, 90) == 1);
	CHECK(Rad_Steps(10, 0) == 10);
}


TEST_CASE("the level falls off with distance")
{
	CHECK(Rad_Amount(0, 640, 500) == doctest::Approx(500));
	CHECK(Rad_Amount(256, 640, 500) == doctest::Approx(300));
	CHECK(Rad_Amount(640, 640, 500) == 0.0);
	CHECK(Rad_Amount(641, 640, 500) == 0.0);
	CHECK(Rad_Amount(0, 0, 500) == 0.0);
}


TEST_CASE("values shrink with the life that is left")
{
	CHECK(Rad_Remaining(500, 400, 400) == 500);
	CHECK(Rad_Remaining(500, 100, 400) == 125);
	CHECK(Rad_Remaining(-400, 100, 400) == -100);
	CHECK(Rad_Remaining(500, 0, 400) == 0);
	CHECK(Rad_Remaining(500, 10, 0) == 0);
	CHECK(Rad_Remaining(INT_MAX, INT_MAX, INT_MAX) == INT_MAX);
}


TEST_CASE("a hit can't pass the maximum")
{
	CHECK(Rad_Room(100, 50, 500) == 50);
	CHECK(Rad_Room(400, 300, 500) == 100);
	CHECK(Rad_Room(600, 300, 500) == 0);
	CHECK(Rad_Room(INT_MAX, INT_MAX, 500) == 0);
}


TEST_CASE("damage is the level times the factor")
{
	CHECK(Rad_Damage(500, 0.2) == 100);
	CHECK(Rad_Damage(4, 0.2) == 0);
	CHECK(Rad_Damage(500, -1.0) == 0);
}


TEST_CASE("light values are limited")
{
	CHECK(Rad_Light_Intensity(500, 0.1) == 50);
	CHECK(Rad_Light_Intensity(500, 100.0) == RAD_LIGHT_LIMIT);
	CHECK(Rad_Light_Intensity(1, 0.0) == 1);

	CHECK(Rad_Tint(255, 1000, 1.0) == 1000);
	CHECK(Rad_Tint(255, 1000, 5.0) == RAD_LIGHT_LIMIT);
	CHECK(Rad_Tint(-128, 1000, 1.0) == -501);
	CHECK(Rad_Tint(-128, 1000, 100.0) == -RAD_LIGHT_LIMIT);
}
