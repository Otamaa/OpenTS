/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "audio/audiobag.h"

#include "audio/audiosample.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string_view>


namespace {

//---------------------------------------------------------------------------
// On-disk layout
//---------------------------------------------------------------------------

struct IdxHeaderType {
	uint32_t Magic;
	uint32_t Version;
	uint32_t Count;
};
static_assert(sizeof(IdxHeaderType) == 12, "the IDX header is 12 bytes on disk");

struct IdxRecordType {
	char Name[16];
	uint32_t Offset;
	uint32_t Size;
	uint32_t Rate;
	uint32_t Flags;
	uint32_t ChunkSize;
};
static_assert(sizeof(IdxRecordType) == 36, "an IDX record is 36 bytes on disk");

// Version 1 records end before ChunkSize.
size_t const IDX_V1_RECORD_BYTES = 32;

uint32_t const IDX_FLAG_STEREO = 0x1;
uint32_t const IDX_FLAG_16BIT = 0x4;
uint32_t const IDX_FLAG_IMA_ADPCM = 0x8;

uint16_t const WAVE_TAG_PCM = 0x0001;
uint16_t const WAVE_TAG_IMA_ADPCM = 0x0011;

struct WaveFormatType {
	uint16_t Tag;
	uint16_t Channels;
	uint32_t Rate;
	uint32_t BytesPerSecond;
	uint16_t BlockAlign;
	uint16_t Bits;
	uint16_t ExtraBytes;
	uint16_t SamplesPerBlock;
};
static_assert(sizeof(WaveFormatType) == 20, "the IMA ADPCM format chunk is 20 bytes");

uint32_t const WAVE_PCM_FORMAT_BYTES = 16;


//---------------------------------------------------------------------------
// Helpers
//---------------------------------------------------------------------------

std::string Upper(std::string_view text)
{
	std::string result(text);
	for (char & c : result) {
		c = (char)std::toupper((unsigned char)c);
	}
	return(result);
}


// A name that fills the field has no terminator.
std::string Record_Name(IdxRecordType const & record)
{
	char const * end = std::find(record.Name, record.Name + sizeof(record.Name), '\0');
	return(Upper(std::string_view(record.Name, (size_t)(end - record.Name))));
}


bool Make_Format(uint32_t flags, uint32_t rate, uint32_t chunksize, WaveFormatType & format)
{
	if (rate == 0) {
		return(false);
	}
	format = {};
	format.Channels = (flags & IDX_FLAG_STEREO) ? 2 : 1;
	format.Rate = rate;

	if ((flags & IDX_FLAG_IMA_ADPCM) == 0) {
		format.Tag = WAVE_TAG_PCM;
		format.Bits = (flags & IDX_FLAG_16BIT) ? 16 : 8;
		format.BlockAlign = (uint16_t)(format.Channels * format.Bits / 8);
		format.BytesPerSecond = rate * format.BlockAlign;
		return(true);
	}

	// A block is a 4 byte state per channel, then two samples per byte.
	uint32_t const state = 4u * format.Channels;
	if (chunksize <= state || chunksize > UINT16_MAX) {
		return(false);
	}
	format.Tag = WAVE_TAG_IMA_ADPCM;
	format.Bits = 4;
	format.BlockAlign = (uint16_t)chunksize;
	format.ExtraBytes = 2;
	format.SamplesPerBlock = (uint16_t)((chunksize - state) * 2 / format.Channels + 1);
	format.BytesPerSecond = (uint32_t)((uint64_t)rate * chunksize / format.SamplesPerBlock);
	return(true);
}


void Append(std::vector<uint8_t> & out, void const * data, size_t size)
{
	uint8_t const * bytes = static_cast<uint8_t const *>(data);
	out.insert(out.end(), bytes, bytes + size);
}


void Append_U32(std::vector<uint8_t> & out, uint32_t value)
{
	Append(out, &value, sizeof(value));
}


void Build_Wave(WaveFormatType const & format, std::vector<uint8_t> const & data, std::vector<uint8_t> & wave)
{
	uint32_t const formatbytes = format.Tag == WAVE_TAG_PCM ? WAVE_PCM_FORMAT_BYTES : (uint32_t)sizeof(format);
	uint32_t const databytes = (uint32_t)data.size();
	uint32_t const padding = databytes & 1;
	uint32_t const riffbytes = 4 + 8 + formatbytes + 8 + databytes + padding;

	wave.clear();
	wave.reserve(8 + (size_t)riffbytes);
	Append(wave, "RIFF", 4);
	Append_U32(wave, riffbytes);
	Append(wave, "WAVEfmt ", 8);
	Append_U32(wave, formatbytes);
	Append(wave, &format, formatbytes);
	Append(wave, "data", 4);
	Append_U32(wave, databytes);
	Append(wave, data.data(), data.size());
	wave.resize(wave.size() + padding);
}

} // namespace


char const * Audio_Trim_Sample_Name(char const * name)
{
	while (name != nullptr && (*name == '$' || *name == '#')) {
		name++;
	}
	return(name);
}


//---------------------------------------------------------------------------
// Loading
//---------------------------------------------------------------------------

bool AudioBankClass::Load(char const * basename, AudioAssetReaderClass & reader)
{
	std::string const base(basename);
	std::vector<uint8_t> index;
	if (!reader.Read((base + ".IDX").c_str(), index) || index.size() < sizeof(IdxHeaderType)) {
		return(false);
	}

	std::string bagname = base + ".BAG";
	std::vector<uint8_t> probe;
	if (!reader.Read_Range(bagname.c_str(), 0, 0, probe)) {
		return(false);
	}

	IdxHeaderType header;
	std::memcpy(&header, index.data(), sizeof(header));
	size_t const stride = header.Version == 1 ? IDX_V1_RECORD_BYTES : sizeof(IdxRecordType);
	if (header.Count > (index.size() - sizeof(header)) / stride) {
		return(false);
	}

	size_t const bag = Bags.size();
	Bags.push_back(std::move(bagname));

	uint8_t const * cursor = index.data() + sizeof(header);
	for (uint32_t i = 0; i < header.Count; i++, cursor += stride) {
		IdxRecordType record = {};
		std::memcpy(&record, cursor, stride);
		Table.insert_or_assign(Record_Name(record),
			EntryType{bag, record.Offset, record.Size, record.Rate, record.Flags, record.ChunkSize});
	}
	return(true);
}


unsigned AudioBankClass::Load_Standard(AudioAssetReaderClass & reader)
{
	unsigned loaded = 0;
	loaded += Load("AUDIO", reader) ? 1 : 0;
	loaded += Load("ARES", reader) ? 1 : 0;

	for (int i = 1; i < 100; i++) {
		char name[16];
		std::snprintf(name, sizeof(name), "AUDIO%02d", i);
		loaded += Load(name, reader) ? 1 : 0;
	}
	return(loaded);
}


void AudioBankClass::Clear(void)
{
	Table.clear();
	Bags.clear();
}


//---------------------------------------------------------------------------
// Lookup
//---------------------------------------------------------------------------

AudioBankClass::EntryType const * AudioBankClass::Find(char const * name) const
{
	name = Audio_Trim_Sample_Name(name);
	if (name == nullptr || name[0] == '\0' || Table.empty()) {
		return(nullptr);
	}
	auto const it = Table.find(Upper(name));
	return(it == Table.end() ? nullptr : &it->second);
}


bool AudioBankClass::Contains(char const * name) const
{
	return(Find(name) != nullptr);
}


std::vector<AudioBankClass::InfoType> AudioBankClass::List(void) const
{
	std::vector<InfoType> list;
	list.reserve(Table.size());
	for (auto const & [name, entry] : Table) {
		char const * format = (entry.Flags & IDX_FLAG_IMA_ADPCM) ? "IMA ADPCM" : (entry.Flags & IDX_FLAG_16BIT) ? "PCM 16" : "PCM 8";
		unsigned const channels = (entry.Flags & IDX_FLAG_STEREO) ? 2 : 1;
		list.push_back({name, Bags[entry.Bag], entry.Size, entry.Rate, channels, format});
	}
	std::ranges::sort(list, {}, &InfoType::Name);
	return(list);
}


bool AudioBankClass::Read_Wave(char const * name, AudioAssetReaderClass & reader, std::vector<uint8_t> & wave) const
{
	EntryType const * entry = Find(name);
	if (entry == nullptr || entry->Size == 0) {
		return(false);
	}

	WaveFormatType format;
	if (!Make_Format(entry->Flags, entry->Rate, entry->ChunkSize, format)) {
		return(false);
	}

	std::vector<uint8_t> data;
	if (!reader.Read_Range(Bags[entry->Bag].c_str(), entry->Offset, entry->Size, data)) {
		return(false);
	}

	Build_Wave(format, data, wave);
	return(true);
}
