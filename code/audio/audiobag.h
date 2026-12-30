/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Red Alert 2 sound banks: an IDX file that names samples and a BAG file that
// holds their data. The layout follows AudioIDXData in gibbo101/ra2-decomp and
// the merging of several banks follows Audio.cpp in Otamaa/Phobos-Minimal.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>


class AudioAssetReaderClass;


// Skips the '$' and '#' markers that RA2 sound lists put before a sample name.
char const * Audio_Trim_Sample_Name(char const * name);


class AudioBankClass
{
	public:
		struct InfoType {
			std::string Name;
			std::string Bank;
			uint32_t Size;
			uint32_t Rate;
			unsigned Channels;
			char const * Format;
		};

		// Every sample, sorted by name.
		std::vector<InfoType> List(void) const;

		// Adds BASENAME.IDX and BASENAME.BAG. A sample replaces one of the same
		// name from an earlier bank. A missing or damaged bank changes nothing.
		bool Load(char const * basename, AudioAssetReaderClass & reader);

		// Loads AUDIO, ARES, then AUDIO01 to AUDIO99, and returns how many loaded.
		unsigned Load_Standard(AudioAssetReaderClass & reader);

		void Clear(void);

		bool Contains(char const * name) const;
		unsigned Count(void) const { return((unsigned)Table.size()); }

		// Produces the named sample as a WAV file image.
		bool Read_Wave(char const * name, AudioAssetReaderClass & reader, std::vector<uint8_t> & wave) const;

	private:
		struct EntryType {
			size_t Bag;
			uint32_t Offset;
			uint32_t Size;
			uint32_t Rate;
			uint32_t Flags;
			uint32_t ChunkSize;
		};

		EntryType const * Find(char const * name) const;

		std::vector<std::string> Bags;
		std::unordered_map<std::string, EntryType> Table;
};
