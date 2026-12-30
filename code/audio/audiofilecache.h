/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Keeps the undecoded bytes of audio files, so a sample or a voice line that
// plays again is not read from disk again. Game thread only.

#pragma once

#include "audio/audiosample.h"

#include <list>
#include <memory>
#include <string>
#include <unordered_map>


class AudioFileCacheClass : public AudioAssetReaderClass
{
	public:
		using BlobType = std::shared_ptr<std::vector<uint8_t> const>;

		AudioFileCacheClass(AudioAssetReaderClass & source, size_t budget, size_t maxfile);

		bool Read(char const * filename, std::vector<uint8_t> & bytes) override;
		bool Read_Range(char const * filename, size_t offset, size_t size, std::vector<uint8_t> & bytes) override;

		// The whole file, or null when it is missing. The blob stays valid after
		// the cache drops it.
		BlobType Fetch(char const * filename);

		// Forgets everything, including which files were missing. Call when the
		// mounted archives change.
		void Clear(void);

		AudioAssetReaderClass & Source(void) { return(Inner); }
		size_t Bytes(void) const { return(TotalBytes); }
		unsigned Count(void) const { return((unsigned)Table.size()); }

	private:
		struct EntryType {
			BlobType Blob;
			std::list<std::string>::iterator Age;
		};

		EntryType const * Find(std::string const & key);
		BlobType Keep(std::string const & key, BlobType blob);
		void Evict_To_Budget(void);

		AudioAssetReaderClass & Inner;
		std::unordered_map<std::string, EntryType> Table;
		std::list<std::string> Recent;		// Most recently used first.
		size_t Budget;
		size_t MaxFile;
		size_t TotalBytes = 0;
};
