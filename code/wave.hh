/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// An index into WaveTypes. The built-in waves come first, and those [WaveTypes] adds follow them.
enum WaveType {
	WAVE_SONIC,
	WAVE_BIG_LASER,
	WAVE_LASER,
	WAVE_MAGNETRON,

	WAVE_BUILTIN_COUNT,

	WAVE_NONE = -1,
	WAVE_FIRST = 0,
};

// How a wave moves, draws and harms. Every wave type uses one of these.
enum WaveBehaviorType {
	WAVE_BEHAVIOR_SONIC,
	WAVE_BEHAVIOR_LASER,
	WAVE_BEHAVIOR_MAGNETIC,
};
