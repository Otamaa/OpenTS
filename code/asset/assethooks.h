/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <atomic>

class MixFileClass;


// The file layer reports through these pointers, so it links without the asset manager.
// Every pointer is null until AssetManager::Install has run.
struct AssetHooks
{
	static inline void (*FileOpened)(void const * file, char const * name, MixFileClass const * mix) = nullptr;
	static inline void (*FileClosed)(void const * file) = nullptr;
	static inline void const * (*Override)(char const * name) = nullptr;
	static inline void (*Retrieved)(char const * name, MixFileClass const * mix) = nullptr;
	static inline void (*MixMounted)(MixFileClass const * mix) = nullptr;
	static inline void (*MixUnmounted)(MixFileClass const * mix) = nullptr;
	// Returns true when it took ownership of a new[] char block.
	static inline bool (*Retain)(char const * name, char * data, int size) = nullptr;
	static inline bool (*Holding)(void) = nullptr;
	// Shape data for a .PNG art name, which never comes from a mix.
	static inline void const * (*ArtShape)(char const * name) = nullptr;

	// Advances whenever a name may resolve to a different address. AssetRef watches it.
	static inline std::atomic<unsigned> Epoch{1};
	static void Changed(void) { Epoch.fetch_add(1); }
};
