/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Takes sound definitions the whole way: INI text, sample files, event pool and
// mixer. The last case checks your own files and needs no other case's data:
//   OPENTS_SOUND_DIR  folder with the INI and the extracted .AUD/.WAV files
//   OPENTS_SOUND_INI  INI file name in that folder, SOUND.INI if unset

#include "audio/audioevent.h"
#include "audio/audiomixer.h"
#include "audio/audiodecode.h"
#include "audio/audiosample.h"
#include "ini.h"
#include "voc.h"
#include "xstraw.h"

#include "doctest/doctest.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>


static std::string Upper(std::string text)
{
	for (char & c : text) {
		c = (char)std::toupper((unsigned char)c);
	}
	return(text);
}


static void Read_Text(INIClass & ini, std::string const & text)
{
	BufferStraw straw(text.data(), (int)text.size());
	ini.Load(straw);
}


// A 16-bit mono PCM WAV at 48000 Hz, so that 48 frames last a millisecond.
static std::vector<uint8_t> Make_Wav(unsigned milliseconds)
{
	std::vector<uint8_t> wav;
	auto put = [&wav](uint32_t value, int bytes) {
		for (int i = 0; i < bytes; i++) {
			wav.push_back((uint8_t)(value >> (8 * i)));
		}
	};
	auto tag = [&wav](char const * text) { wav.insert(wav.end(), text, text + 4); };

	uint32_t const frames = milliseconds * 48;
	tag("RIFF");
	put(36 + frames * 2, 4);
	tag("WAVE");
	tag("fmt ");
	put(16, 4);
	put(1, 2);
	put(1, 2);
	put(48000, 4);
	put(96000, 4);
	put(2, 2);
	put(16, 2);
	tag("data");
	put(frames * 2, 4);
	for (uint32_t i = 0; i < frames; i++) {
		put(8000, 2);
	}
	return(wav);
}


class MemoryReaderClass : public AudioAssetReaderClass
{
	public:
		std::map<std::string, std::vector<uint8_t>> Files;

		bool Read(char const * filename, std::vector<uint8_t> & bytes) override
		{
			auto const found = Files.find(Upper(filename));
			if (found == Files.end()) {
				return(false);
			}
			bytes = found->second;
			return(true);
		}
};


// Loose files of one folder, found without regard to case.
class FolderReaderClass : public AudioAssetReaderClass
{
	public:
		explicit FolderReaderClass(std::filesystem::path const & folder)
		{
			for (auto const & entry : std::filesystem::directory_iterator(folder)) {
				if (entry.is_regular_file()) {
					Paths[Upper(entry.path().filename().string())] = entry.path();
				}
			}
		}

		bool Read(char const * filename, std::vector<uint8_t> & bytes) override
		{
			auto const found = Paths.find(Upper(filename));
			if (found == Paths.end()) {
				return(false);
			}
			std::ifstream file(found->second, std::ios::binary);
			bytes.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
			return(!bytes.empty());
		}

	private:
		std::map<std::string, std::filesystem::path> Paths;
};


class ProviderClass : public AudioClipProviderClass
{
	public:
		ProviderClass(AudioSampleCacheClass & cache, AudioAssetReaderClass & reader) : Cache(cache), Reader(reader) {}

		AudioSampleClass * Acquire(AudioEventTypeClass const & type, unsigned sound) override
		{
			if (sound >= type.SoundCount) {
				return(nullptr);
			}
			AudioSampleClass * const sample = Cache.Acquire_Named(type.Sounds[sound], Reader);
			Pins += sample != nullptr;
			return(sample);
		}

		void Release(AudioSampleClass * sample) override
		{
			Pins -= sample != nullptr;
			Cache.Release(sample);
		}

		int Pins = 0;

	private:
		AudioSampleCacheClass & Cache;
		AudioAssetReaderClass & Reader;
};


// Every [SoundList] entry without its section, and every sample that doesn't load.
static std::vector<std::string> Find_Problems(INIClass const & ini, AudioAssetReaderClass & reader)
{
	std::vector<std::string> problems;
	AudioEventTypeClass defaults;
	VocClass::Read_Defaults(ini, defaults);

	AudioSampleCacheClass cache;
	int const count = ini.Entry_Count("SoundList");
	for (int i = 0; i < count; i++) {
		char name[32] = {};	// Init_Vocs cuts names at the same length.
		ini.Get_String("SoundList", ini.Get_Entry("SoundList", i), "", name, sizeof(name));
		if (name[0] == '\0') {
			continue;
		}
		AudioEventTypeClass type;
		if (!VocClass::Read_Type(ini, name, defaults, type)) {
			// Normal for a sound that only has its own name, so it's still loaded.
			MESSAGE("no section (defaults used): " << name);
		}
		for (unsigned s = 0; s < type.SoundCount; s++) {
			AudioSampleClass * const sample = cache.Acquire_Named(type.Sounds[s], reader);
			if (sample == nullptr) {
				problems.push_back(std::string(name) + " -> " + type.Sounds[s]);
			}
			cache.Release(sample);
		}
	}
	return(problems);
}


// A definition, its files, and what plays it.
struct LoadFixture
{
	INIClass ini;
	MemoryReaderClass reader;
	AudioSampleCacheClass cache;
	ProviderClass provider{cache, reader};
	AudioMixerClass mixer;
	AudioEventPoolClass pool;
	AudioEventTypeClass defaults;
	AudioEventTypeClass type;
	unsigned now = 0;

	LoadFixture(void)
	{
		Read_Text(ini,
			"[SoundList]\n"
			"0=PLAIN\n"
			"1=LOOPER\n"
			"2=HALF\n"
			"[Defaults]\n"
			"Volume=100\n"
			"[PLAIN]\n"
			"Priority=NORMAL\n"
			"[LOOPER]\n"
			"Sounds=IN BODY OUT\n"
			"Control=ATTACK DECAY\n"
			"[HALF]\n"
			"Sounds=GONE PLAIN\n"
			"Control=ALL\n"
			"[QUIET]\n"
			"Sounds=PLAIN\n"
			"Volume=25\n");
		reader.Files["PLAIN.WAV"] = Make_Wav(100);
		reader.Files["IN.WAV"] = Make_Wav(50);
		reader.Files["BODY.WAV"] = Make_Wav(100);
		reader.Files["OUT.WAV"] = Make_Wav(50);
		VocClass::Read_Defaults(ini, defaults);
		REQUIRE(mixer.Init(48000, 2));
		REQUIRE(pool.Init(&mixer, &provider));
	}

	AudioHandle Start(char const * name)
	{
		REQUIRE(VocClass::Read_Type(ini, name, defaults, type));
		return(pool.Start(type, AUDIO_GROUP_SFX, 1.0f, 0.0f));
	}

	// Runs for the given time and returns how long something was audible, and the peak.
	int Run(int milliseconds, float * peak = nullptr)
	{
		int audible = 0;
		float block[96];
		for (int t = 0; t < milliseconds; t++) {
			pool.Service(++now);
			mixer.Render(block, 48);
			float loudest = 0.0f;
			for (float sample : block) {
				loudest = std::fmax(loudest, std::fabs(sample));
			}
			audible += loudest > 0.001f;
			if (peak != nullptr) {
				*peak = std::fmax(*peak, loudest);
			}
		}
		return(audible);
	}
};


TEST_CASE_FIXTURE(LoadFixture, "a section without Sounds= loads the file named after it, plays it, and lets it go")
{
	AudioHandle const handle = Start("PLAIN");
	CHECK(Run(300) == doctest::Approx(100).epsilon(0.1));
	CHECK(pool.State(handle) != AUDIO_EVENT_PLAYING);
	CHECK(provider.Pins == 0);
}


TEST_CASE_FIXTURE(LoadFixture, "attack, body and decay files all load and play in one run")
{
	Start("LOOPER");
	CHECK(Run(400) == doctest::Approx(200).epsilon(0.1));
	CHECK(cache.Count() == 3u);
	CHECK(provider.Pins == 0);
}


TEST_CASE_FIXTURE(LoadFixture, "a missing sound is skipped and the rest of the event plays")
{
	Start("HALF");
	CHECK(Run(300) == doctest::Approx(100).epsilon(0.1));
}


TEST_CASE_FIXTURE(LoadFixture, "Volume= from the INI changes what is heard")
{
	float loud = 0.0f;
	Start("PLAIN");
	Run(200, &loud);
	float quiet = 0.0f;
	Start("QUIET");
	Run(200, &quiet);
	CHECK(quiet > 0.0f);
	CHECK(quiet < loud * 0.5f);
}


TEST_CASE_FIXTURE(LoadFixture, "the list check reports exactly the samples that don't load")
{
	std::vector<std::string> problems = Find_Problems(ini, reader);
	REQUIRE(problems.size() == 1u);
	CHECK(problems[0] == "HALF -> GONE");

	reader.Files["BODY.WAV"] = std::vector<uint8_t>(5, 0);
	problems = Find_Problems(ini, reader);
	CHECK(problems.size() == 2u);
}


// The prefixes of Yuri's Revenge are not stripped. Update this if you add that.
TEST_CASE_FIXTURE(LoadFixture, "a $ or # prefix stays part of the file name")
{
	Read_Text(ini, "[PREFIXED]\nSounds=$PLAIN #BODY\n");
	REQUIRE(VocClass::Read_Type(ini, "PREFIXED", defaults, type));
	CHECK(std::string(type.Sounds[0]) == "$PLAIN");
	CHECK(std::string(type.Sounds[1]) == "#BODY");
	CHECK(cache.Acquire_Named(type.Sounds[0], reader) == nullptr);
}


TEST_CASE("your own sound INI: every listed sample loads")
{
	char const * const folder = std::getenv("OPENTS_SOUND_DIR");
	if (folder == nullptr) {
		MESSAGE("skipped: OPENTS_SOUND_DIR is not set");
		return;
	}
	char const * const file = std::getenv("OPENTS_SOUND_INI");

	REQUIRE_MESSAGE(std::filesystem::is_directory(folder), "not a folder: " << folder);
	FolderReaderClass reader(folder);
	std::vector<uint8_t> text;
	REQUIRE_MESSAGE(reader.Read(file != nullptr ? file : "SOUND.INI", text), "the INI was not found");

	INIClass ini;
	Read_Text(ini, std::string(text.begin(), text.end()));
	REQUIRE(ini.Entry_Count("SoundList") > 0);

	std::vector<std::string> const problems = Find_Problems(ini, reader);
	for (std::string const & problem : problems) {
		MESSAGE("did not load: " << problem);
	}
	CHECK(problems.empty());
}
