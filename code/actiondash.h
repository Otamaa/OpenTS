/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * The dashes of an order line for the GPU overlay (actionline.cpp). The line drawer walks steps
 * 0..steps, one pixel along the major axis each; a dash is a run of steps whose pattern entry is on.
 * Each dash is handed to emit as fractions t0..t1 of the line. The overlay drops a zero-length line,
 * so a one-step dash (the target laser's one-on, one-off pattern) gets half a pixel of length.
 */
namespace ActionDash
{
	int const PATTERN_LENGTH = 16;

	template <typename Emit>
	void Runs(int steps, bool const * pattern, int offset, Emit && emit)
	{
		if (steps <= 0) {
			return;
		}
		int run_start = -1;
		for (int step = 0; step <= steps + 1; step++) {
			bool const on = step <= steps && pattern[(offset + step) & (PATTERN_LENGTH - 1)];
			if (on && run_start < 0) {
				run_start = step;
			} else if (!on && run_start >= 0) {
				float const nudge = (step - 1 == run_start) ? 0.25f : 0.0f;
				emit(((float)run_start - nudge) / (float)steps, ((float)(step - 1) + nudge) / (float)steps);
				run_start = -1;
			}
		}
	}
}
