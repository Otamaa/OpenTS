/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "asset/assethooks.h"

#include <cstring>
#include <string>
#include <utility>


class ShapeSet;


// Defined in mixfile.cpp, so this header can be included anywhere.
struct AssetResolver
{
	// The address in a mounted and cached archive, or null.
	static void const * Find(char const * name);
	// A private copy that is never freed, for consumers that keep the pointer.
	static void const * Keep(char const * name);
};


// Names an asset instead of holding its address. The address is looked up again after any
// archive is mounted, reordered, cached or released. It does not keep the asset loaded, so
// use the pointer at once and do not store it. Main thread only.
template<class T>
class AssetRef
{
	public:
		explicit AssetRef(std::string name) : Name(std::move(name)) {}

		// Null when no mounted and cached archive holds the name.
		T const * Get(void) const
		{
			unsigned const now = AssetHooks::Epoch.load();
			if (Seen != now) {
				Pointer = static_cast<T const *>(AssetResolver::Find(Name.c_str()));
				Seen = now;
			}
			return(Pointer);
		}

		// Copies the asset out, for data the game converts or changes. Leaves out alone on failure.
		bool Copy_To(T & out) const
		{
			T const * source = Get();
			if (source == nullptr) {
				return(false);
			}
			std::memmove(static_cast<void *>(&out), source, sizeof(T));
			return(true);
		}

		char const * Asset_Name(void) const { return(Name.c_str()); }

	private:
		std::string Name;
		mutable T const * Pointer = nullptr;
		mutable unsigned Seen = 0;
};
