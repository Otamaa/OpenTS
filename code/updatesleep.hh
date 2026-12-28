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

// How long an object's AI can be skipped, after UpdateSleepTime in Zero Hour.
// A number between the two named values is a count of frames.
enum UpdateSleepTime : unsigned int {
	UPDATE_SLEEP_NONE = 0,
	UPDATE_SLEEP_FOREVER = 0x3FFFFFFF
};
