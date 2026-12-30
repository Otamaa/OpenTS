/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "audio/audiofilecache.h"

#include <cctype>


namespace {

std::string File_Key(char const * filename)
{
	std::string key(filename);
	for (char & c : key) {
		c = (char)std::toupper((unsigned char)c);
	}
	return(key);
}


std::string Range_Key(char const * filename, size_t offset, size_t size)
{
	return(File_Key(filename) + '|' + std::to_string(offset) + '|' + std::to_string(size));
}


size_t Blob_Bytes(AudioFileCacheClass::BlobType const & blob)
{
	return(blob != nullptr ? blob->size() : 0);
}


bool Copy_Out(AudioFileCacheClass::BlobType const & blob, std::vector<uint8_t> & bytes)
{
	if (blob == nullptr) {
		return(false);
	}
	bytes = *blob;
	return(true);
}

} // namespace


AudioFileCacheClass::AudioFileCacheClass(AudioAssetReaderClass & source, size_t budget, size_t maxfile) :
	Inner(source),
	Budget(budget),
	MaxFile(maxfile)
{
}


bool AudioFileCacheClass::Read(char const * filename, std::vector<uint8_t> & bytes)
{
	return(Copy_Out(Fetch(filename), bytes));
}


bool AudioFileCacheClass::Read_Range(char const * filename, size_t offset, size_t size, std::vector<uint8_t> & bytes)
{
	std::string const key = Range_Key(filename, offset, size);
	if (EntryType const * entry = Find(key)) {
		return(Copy_Out(entry->Blob, bytes));
	}

	auto data = std::make_shared<std::vector<uint8_t>>();
	BlobType blob;
	if (Inner.Read_Range(filename, offset, size, *data)) {
		blob = std::move(data);
	}
	return(Copy_Out(Keep(key, std::move(blob)), bytes));
}


AudioFileCacheClass::BlobType AudioFileCacheClass::Fetch(char const * filename)
{
	std::string const key = File_Key(filename);
	if (EntryType const * entry = Find(key)) {
		return(entry->Blob);
	}

	auto data = std::make_shared<std::vector<uint8_t>>();
	BlobType blob;
	if (Inner.Read(filename, *data)) {
		blob = std::move(data);
	}
	return(Keep(key, std::move(blob)));
}


void AudioFileCacheClass::Clear(void)
{
	Table.clear();
	Recent.clear();
	TotalBytes = 0;
}


AudioFileCacheClass::EntryType const * AudioFileCacheClass::Find(std::string const & key)
{
	auto it = Table.find(key);
	if (it == Table.end()) {
		return(nullptr);
	}
	Recent.splice(Recent.begin(), Recent, it->second.Age);
	return(&it->second);
}


AudioFileCacheClass::BlobType AudioFileCacheClass::Keep(std::string const & key, BlobType blob)
{
	size_t const size = Blob_Bytes(blob);
	if (size > MaxFile || size > Budget) {
		return(blob);
	}
	Recent.push_front(key);
	Table.emplace(key, EntryType{blob, Recent.begin()});
	TotalBytes += size;
	Evict_To_Budget();
	return(blob);
}


void AudioFileCacheClass::Evict_To_Budget(void)
{
	while (TotalBytes > Budget && !Recent.empty()) {
		auto it = Table.find(Recent.back());
		TotalBytes -= Blob_Bytes(it->second.Blob);
		Table.erase(it);
		Recent.pop_back();
	}
}
