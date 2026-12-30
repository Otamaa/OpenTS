/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 ra2-decomp contributors
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>

// The signatures of a CSF string table, as they read little-endian.
inline constexpr std::uint32_t CSF_SIGNATURE = 0x43534620;			// " FSC"
inline constexpr std::uint32_t CSF_LABEL_SIGNATURE = 0x4C424C20;	// " LBL"
inline constexpr std::uint32_t CSF_VALUE_SIGNATURE = 0x53545220;	// " RTS"
inline constexpr std::uint32_t CSF_EXVALUE_SIGNATURE = 0x53545257;	// "WRTS"

enum class CSFLanguage : std::int32_t {
	ANY = -1,
	US = 0,
	UK = 1,
	GERMAN = 2,
	FRENCH = 3,
	SPANISH = 4,
	ITALIAN = 5,
	JAPANESE = 6,
	JABBERWOCKIE = 7,
	KOREAN = 8,
	CHINESE = 9
};

// Which language a table must be in to be taken.
enum class CSFRole {
	BASE,				// Any language; it sets the language of the game's text.
	ANY_LANGUAGE,		// Any language.
	SAME_LANGUAGE		// The language of the tables before it, or one marked for every language.
};
