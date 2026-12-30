/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 ra2-decomp contributors
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Ported from src/pixelfx.cpp of https://github.com/gibbo101/ra2-decomp.

#include "always.h"

#include "pixelfx.h"

#include "globals.h"
#include "tiberium.h"

#include <algorithm>
#include <random>

// The offset ranges and timings below are those of the ore glint in Yuri's Revenge.
static constexpr int SOURCE_TILE_W = 60;
static constexpr int SOURCE_TILE_H = 30;
static constexpr int DELAY_MASK = 0xFFF;		// Milliseconds.
static constexpr int RATE_MIN = 15;				// Phase units per millisecond.
static constexpr int RATE_MAX = 30;


// Glints are drawn at the local frame rate, so they must not draw from the game's generators.
static int Glint_Random(void)
{
	static std::minstd_rand generator;
	return(static_cast<int>(generator() >> 8));
}


PixelFXClass::PixelFXClass(TiberiumClass const & tiberium)
{
	Init(tiberium);
}


/// <summary>
/// Restarts the glint at a new random position, delay and speed, with the colors of the
/// given Tiberium type.
/// </summary>
void PixelFXClass::Init(TiberiumClass const & tiberium)
{
	int const r = Glint_Random();

	// The source's offsets are sized for its larger tiles.
	OffsetX = ((r & 0x3F) - 0x1F) * ISO_TILE_PIXEL_W / SOURCE_TILE_W;
	OffsetY = (((r >> 5) & 0x1F) - 0xF) * ISO_TILE_PIXEL_H / SOURCE_TILE_H;

	Peak = tiberium.PixelFXColor;
	Dim = tiberium.PixelFXDimColor;
	Current = Dim;

	Phase = 0;
	Rate = Glint_Random() % (RATE_MAX - RATE_MIN + 1) + RATE_MIN;
	Life = Glint_Random() & DELAY_MASK;
}


/// <summary>
/// Advances the glint and recomputes its color.
/// </summary>
/// <param name="elapsed">Milliseconds since the previous frame.</param>
void PixelFXClass::Update(int elapsed)
{
	Phase = std::min(Phase + Rate * elapsed, PHASE_END);

	int t = Phase & (PHASE_HALF - 1);
	if (Phase & PHASE_HALF) {
		t = PHASE_HALF - t;
	}

	auto const blend = [t](int dim, int peak) {
		return(static_cast<unsigned char>((dim * (PHASE_HALF - t) + peak * t) >> PHASE_SHIFT));
	};

	Current = RGBClass(
		blend(Dim.Get_Red(), Peak.Get_Red()),
		blend(Dim.Get_Green(), Peak.Get_Green()),
		blend(Dim.Get_Blue(), Peak.Get_Blue()));
}


/// <summary>
/// Counts down the delay before the glint shows.
/// </summary>
/// <returns>bool; Has the delay run out?</returns>
bool PixelFXClass::Expire(int elapsed)
{
	Life = std::max(Life - elapsed, 0);
	return(Life == 0);
}
