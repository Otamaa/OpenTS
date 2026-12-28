/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Design follows EA's Command & Conquer Generals Zero Hour source.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#pragma once

#include <cstdio>


//----------------------------------------------------------------------------
// A checksum of each object's whole save record, after XferDeepCRC in Zero Hour.
// It covers members that a hand written Compute_CRC leaves out.
//
// Records include local state such as selection, so two healthy peers can differ
// on some lines. Use it to find the object and member behind a desync, not to
// detect one. It renumbers the swizzle table, so never call it during a save.
//----------------------------------------------------------------------------
struct StateDigest
{
	static void Print(FILE * file);
};
