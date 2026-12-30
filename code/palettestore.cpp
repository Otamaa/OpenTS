/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "palettestore.h"


static_assert(sizeof(PaletteClass) == PaletteClass::COLOR_COUNT * 3, "the hash reads the colors as one block");


std::uint64_t PaletteStoreClass::Hash(PaletteClass const & palette)
{
	unsigned char const * bytes = static_cast<unsigned char const *>(palette);

	// 64 bit FNV-1a.
	std::uint64_t hash = 14695981039346656037ULL;
	for (std::size_t index = 0; index < sizeof(PaletteClass); index++) {
		hash ^= bytes[index];
		hash *= 1099511628211ULL;
	}
	return(hash);
}


PaletteID PaletteStoreClass::Find(PaletteClass const & palette, std::uint64_t hash) const
{
	auto const [first, last] = Index.equal_range(hash);
	for (auto entry = first; entry != last; ++entry) {
		if (*Get(entry->second) == palette) {
			return(entry->second);
		}
	}
	return(PaletteID::NONE);
}


PaletteID PaletteStoreClass::Find(PaletteClass const & palette) const
{
	return(Find(palette, Hash(palette)));
}


PaletteID PaletteStoreClass::Intern(PaletteClass const & palette)
{
	std::uint64_t const hash = Hash(palette);

	PaletteID id = Find(palette, hash);
	if (id == PaletteID::NONE) {
		Palettes.push_back(palette);
		id = static_cast<PaletteID>(Palettes.size());
		Index.emplace(hash, id);
	}
	return(id);
}


PaletteClass const * PaletteStoreClass::Get(PaletteID id) const
{
	std::size_t const number = static_cast<std::size_t>(id);
	if (number == 0 || number > Palettes.size()) {
		return(nullptr);
	}
	return(&Palettes[number - 1]);
}
