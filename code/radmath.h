/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Radiation formulas after ra2-decomp (radsite.cpp) and Phobos (Ext/RadSite).
// No engine types here, so the tests can use this header alone.

#pragma once

#include <algorithm>
#include <cstdint>

// Values above this wash out the cell lighting.
inline constexpr int RAD_LIGHT_LIMIT = 2000;


// Frames a site of this level lives.
[[nodiscard]] constexpr int Rad_Duration(int level, int multiple)
{
	std::int64_t const duration = static_cast<std::int64_t>(std::max(level, 0)) * std::max(multiple, 0);
	return(static_cast<int>(std::min<std::int64_t>(duration, INT32_MAX)));
}


// How many decay or fade steps a site takes in its life.
[[nodiscard]] constexpr int Rad_Steps(int duration, int delay)
{
	return(std::max(duration / std::max(delay, 1), 1));
}


// Share of the center level that reaches a cell. Both distances are in leptons.
[[nodiscard]] constexpr double Rad_Amount(int distance, int range, int level)
{
	if (range <= 0 || distance < 0 || distance > range) {
		return(0.0);
	}
	return(static_cast<double>(range - distance) / range * level);
}


// A value that shrinks evenly with the life that is left. Used for the level and the tint.
[[nodiscard]] constexpr int Rad_Remaining(int value, int timeleft, int duration)
{
	if (duration <= 0 || timeleft <= 0) {
		return(0);
	}
	std::int64_t const left = std::min(timeleft, duration);
	return(static_cast<int>(static_cast<std::int64_t>(value) * left / duration));
}


// How much more a site may take when it is hit again.
[[nodiscard]] constexpr int Rad_Room(int current, int amount, int levelmax)
{
	std::int64_t const total = static_cast<std::int64_t>(current) + amount;
	if (total > levelmax) {
		return(std::max(levelmax - current, 0));
	}
	return(std::max(amount, 0));
}


[[nodiscard]] constexpr int Rad_Damage(double celllevel, double levelfactor)
{
	double const damage = celllevel * levelfactor;
	if (!(damage > 0.0)) {
		return(0);
	}
	return(static_cast<int>(std::min(damage, 1000000.0)));
}


// Brightness of a new site's light.
[[nodiscard]] constexpr int Rad_Light_Intensity(int level, double lightfactor)
{
	return(static_cast<int>(std::clamp(level * lightfactor, 1.0, static_cast<double>(RAD_LIGHT_LIMIT))));
}


// Tint of a new site's light. `channel` is 0 to 255, or negative to take color away, and
// `normal` is full light.
[[nodiscard]] constexpr int Rad_Tint(int channel, int normal, double tintfactor)
{
	double const tint = (channel * normal / 255) * tintfactor;
	double const limit = RAD_LIGHT_LIMIT;
	return(static_cast<int>(std::clamp(tint, -limit, limit)));
}
