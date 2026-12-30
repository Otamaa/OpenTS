/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the RA2 sound banks with data built in memory: both index versions,
// later banks replacing earlier samples, PCM and IMA ADPCM decoding, and
// refusal of damaged indexes, and the file cache that spares rereads. Needs no
// game data.

#include "audio/audiobag.h"
#include "audio/audiofilecache.h"
#include "audio/audiosample.h"

#include "doctest/doctest.h"

#include <cstring>
#include <map>
#include <string>

namespace {

uint32_t const PCM16 = 0x2 | 0x4;
uint32_t const ADPCM = 0x8;


class MemoryReaderClass : public AudioAssetReaderClass
{
	public:
		bool Read(char const * filename, std::vector<uint8_t> & bytes) override
		{
			auto it = Files.find(filename);
			if (it == Files.end()) {
				return(false);
			}
			bytes = it->second;
			return(true);
		}

		std::map<std::string, std::vector<uint8_t>> Files;
};


class CountingReaderClass : public MemoryReaderClass
{
	public:
		bool Read(char const * filename, std::vector<uint8_t> & bytes) override
		{
			Reads++;
			return(MemoryReaderClass::Read(filename, bytes));
		}

		int Reads = 0;
};


struct SampleType {
	char const * Name;
	std::vector<uint8_t> Data;
	uint32_t Flags;
	uint32_t ChunkSize;
};


void Append_U32(std::vector<uint8_t> & out, uint32_t value)
{
	uint8_t const * bytes = (uint8_t const *)&value;
	out.insert(out.end(), bytes, bytes + sizeof(value));
}


void Add_Bank(MemoryReaderClass & reader, std::string const & base, std::vector<SampleType> const & samples, uint32_t version = 2)
{
	std::vector<uint8_t> idx;
	std::vector<uint8_t> bag;
	Append_U32(idx, 0x41424147);
	Append_U32(idx, version);
	Append_U32(idx, (uint32_t)samples.size());
	for (SampleType const & sample : samples) {
		char name[16] = {};
		std::strncpy(name, sample.Name, sizeof(name) - 1);
		idx.insert(idx.end(), name, name + sizeof(name));
		Append_U32(idx, (uint32_t)bag.size());
		Append_U32(idx, (uint32_t)sample.Data.size());
		Append_U32(idx, 22050);
		Append_U32(idx, sample.Flags);
		if (version != 1) {
			Append_U32(idx, sample.ChunkSize);
		}
		bag.insert(bag.end(), sample.Data.begin(), sample.Data.end());
	}
	reader.Files[base + ".IDX"] = idx;
	reader.Files[base + ".BAG"] = bag;
}


std::vector<uint8_t> Pcm(int16_t value, unsigned frames)
{
	std::vector<uint8_t> data(frames * sizeof(int16_t));
	for (unsigned i = 0; i < frames; i++) {
		std::memcpy(&data[i * sizeof(int16_t)], &value, sizeof(value));
	}
	return(data);
}

} // namespace


TEST_CASE("Both index versions are read")
{
	for (uint32_t version : {1u, 2u}) {
		MemoryReaderClass reader;
		Add_Bank(reader, "AUDIO", {{"first", Pcm(100, 4), PCM16, 0}, {"second", Pcm(200, 8), PCM16, 0}}, version);
		AudioSampleCacheClass cache;
		REQUIRE(cache.Bank().Load("AUDIO", reader));

		AudioSampleClass * sample = cache.Acquire_Named("SECOND", reader);
		REQUIRE(sample != nullptr);
		CHECK(sample->Rate == 22050);
		CHECK(sample->Frames == 8);
		CHECK(sample->Data()[0] == 200);
		cache.Release(sample);
	}
}


TEST_CASE("A later bank replaces a sample of the same name")
{
	MemoryReaderClass reader;
	Add_Bank(reader, "AUDIO", {{"beep", Pcm(1, 4), PCM16, 0}});
	Add_Bank(reader, "AUDIO01", {{"BEEP", Pcm(2, 4), PCM16, 0}});
	AudioSampleCacheClass cache;
	CHECK(cache.Bank().Load_Standard(reader) == 2);
	CHECK(cache.Bank().Count() == 1);

	AudioSampleClass * sample = cache.Acquire_Named("$#Beep", reader);
	REQUIRE(sample != nullptr);
	CHECK(sample->Data()[0] == 2);
	cache.Release(sample);
}


TEST_CASE("IMA ADPCM blocks decode")
{
	// Predictor 1234, step index 0 and zero nibbles hold the predictor.
	std::vector<uint8_t> block(36, 0);
	block[0] = 1234 & 0xFF;
	block[1] = 1234 >> 8;
	MemoryReaderClass reader;
	Add_Bank(reader, "AUDIO", {{"tone", block, ADPCM, 36}});
	AudioSampleCacheClass cache;
	REQUIRE(cache.Bank().Load("AUDIO", reader));

	AudioSampleClass * sample = cache.Acquire_Named("tone", reader);
	REQUIRE(sample != nullptr);
	CHECK(sample->Frames == 65);
	CHECK(sample->Data()[0] == 1234);
	CHECK(sample->Data()[64] == 1234);
	cache.Release(sample);
}


TEST_CASE("A damaged or incomplete bank is refused")
{
	MemoryReaderClass reader;
	Add_Bank(reader, "AUDIO", {{"beep", Pcm(1, 4), PCM16, 0}});
	AudioBankClass bank;

	SUBCASE("truncated index") {
		reader.Files["AUDIO.IDX"].pop_back();
		CHECK_FALSE(bank.Load("AUDIO", reader));
	}
	SUBCASE("missing bag") {
		reader.Files.erase("AUDIO.BAG");
		CHECK_FALSE(bank.Load("AUDIO", reader));
	}
	CHECK(bank.Count() == 0);
}


TEST_CASE("A sample outside the bag does not play")
{
	MemoryReaderClass reader;
	Add_Bank(reader, "AUDIO", {{"beep", Pcm(1, 4), PCM16, 0}});
	reader.Files["AUDIO.BAG"].pop_back();
	AudioSampleCacheClass cache;
	REQUIRE(cache.Bank().Load("AUDIO", reader));
	CHECK(cache.Acquire_Named("beep", reader) == nullptr);
}


TEST_CASE("A cached file is read once, found or missing")
{
	CountingReaderClass reader;
	reader.Files["A.WAV"] = std::vector<uint8_t>(100, 1);
	AudioFileCacheClass cache(reader, 1000, 1000);
	std::vector<uint8_t> bytes;

	CHECK(cache.Read("A.WAV", bytes));
	CHECK(cache.Read("a.wav", bytes));
	CHECK_FALSE(cache.Read("B.WAV", bytes));
	CHECK_FALSE(cache.Read("B.WAV", bytes));
	CHECK(cache.Read_Range("A.WAV", 10, 5, bytes));
	CHECK(cache.Read_Range("A.WAV", 10, 5, bytes));
	CHECK(bytes.size() == 5);
	CHECK(reader.Reads == 3);

	cache.Clear();
	CHECK(cache.Read("A.WAV", bytes));
	CHECK(reader.Reads == 4);
}


TEST_CASE("The file cache stays in budget and drops the oldest first")
{
	CountingReaderClass reader;
	for (char const * name : {"A", "B", "C"}) {
		reader.Files[name] = std::vector<uint8_t>(100, 1);
	}
	AudioFileCacheClass cache(reader, 250, 200);
	AudioFileCacheClass::BlobType first = cache.Fetch("A");
	cache.Fetch("B");
	cache.Fetch("A");
	cache.Fetch("C");
	CHECK(cache.Bytes() == 200);
	CHECK(reader.Reads == 3);

	cache.Fetch("A");
	CHECK(reader.Reads == 3);
	cache.Fetch("B");
	CHECK(reader.Reads == 4);
	REQUIRE(first.get() != nullptr);
	CHECK(first->size() == 100);
}


TEST_CASE("Banks list their samples by name")
{
	MemoryReaderClass reader;
	Add_Bank(reader, "AUDIO", {{"zulu", Pcm(1, 4), PCM16, 0}, {"alpha", Pcm(1, 4), PCM16, 0}});
	AudioBankClass bank;
	REQUIRE(bank.Load("AUDIO", reader));
	std::vector<AudioBankClass::InfoType> const list = bank.List();
	REQUIRE(list.size() == 2);
	CHECK(list[0].Name == "ALPHA");
	CHECK(list[1].Bank == "AUDIO.BAG");
}
