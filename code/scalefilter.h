/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>


// The [Video] ScaleFilter and Sharpness settings. Presentation only.
struct ScaleFilter
{
	enum Type : int {
		SCALE_FILTER_NONE,
		SCALE_FILTER_CATMULL_ROM,
		SCALE_FILTER_LANCZOS2,
		SCALE_FILTER_XBR,
		SCALE_FILTER_XBR_NOBLEND,
		SCALE_FILTER_XBRZ,
		SCALE_FILTER_COUNT
	};

	static constexpr std::array<char const *, SCALE_FILTER_COUNT> Names = {
		"None", "CatmullRom", "Lanczos2", "xBR", "xBRNoBlend", "xBRZ",
	};

	// Matches without regard to case. An unknown name gives the fallback.
	static constexpr Type From_Name(std::string_view name, Type fallback)
	{
		constexpr auto lower = [](char c) {
			return((c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c);
		};

		for (int index = 0; index < SCALE_FILTER_COUNT; index++) {
			std::string_view const candidate = Names[index];
			if (std::ranges::equal(name, candidate, {}, lower, lower)) {
				return(static_cast<Type>(index));
			}
		}
		return(fallback);
	}

	static constexpr char const * Name(Type type)
	{
		int const index = std::to_underlying(type);
		return(Names[(index >= 0 && index < SCALE_FILTER_COUNT) ? index : 0]);
	}

	static constexpr int Clamp_Sharpness(int percent)
	{
		return(std::clamp(percent, 0, 100));
	}

	// The filters apply to an enlarged frame only; sharpening applies at any size.
	static constexpr bool Is_Active(Type type, int sharpness, bool enlarged)
	{
		return((type != SCALE_FILTER_NONE && enlarged) || sharpness > 0);
	}
};
