/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "palette.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <unordered_map>


enum class PaletteID : std::uint32_t
{
	NONE = 0
};


// Keeps one copy of each distinct palette. A stored palette never moves, changes or goes away
// while the store exists, so it is safe to hold a reference to it. Main thread only.
class PaletteStoreClass
{
	public:
		PaletteStoreClass(void) = default;
		PaletteStoreClass(PaletteStoreClass const &) = delete;
		PaletteStoreClass & operator = (PaletteStoreClass const &) = delete;

		// Returns the ID of the stored palette equal to this one, storing a copy first if needed.
		PaletteID Intern(PaletteClass const & palette);

		// NONE if no equal palette is stored.
		PaletteID Find(PaletteClass const & palette) const;

		// Null for NONE and for an ID this store did not issue.
		PaletteClass const * Get(PaletteID id) const;

		std::size_t Count(void) const { return(Palettes.size()); }

	private:
		static std::uint64_t Hash(PaletteClass const & palette);
		PaletteID Find(PaletteClass const & palette, std::uint64_t hash) const;

		std::deque<PaletteClass> Palettes;
		std::unordered_multimap<std::uint64_t, PaletteID> Index;
};
