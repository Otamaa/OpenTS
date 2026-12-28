/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Native .otspak archive support.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#include "pngart.h"

#include <miniz/miniz.h>

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>


using ByteList = std::vector<std::uint8_t>;


//----------------------------------------------------------------------------
// PNG reading
//----------------------------------------------------------------------------
struct PngLayoutStruct
{
	int Depth = 0;
	int Colour = 0;
	int Channels = 0;
	ByteList Packed;		// The IDAT chunks, joined.
};


static std::uint32_t Big_32(std::uint8_t const * at)
{
	return((static_cast<std::uint32_t>(at[0]) << 24) | (at[1] << 16) | (at[2] << 8) | at[3]);
}


static bool Read_Header(std::span<std::uint8_t const> data, PngImageStruct & image, PngLayoutStruct & layout)
{
	if (data.size() != 13 || data[10] != 0 || data[11] != 0 || data[12] != 0) {
		return(false);
	}

	std::uint32_t const width = Big_32(data.data());
	std::uint32_t const height = Big_32(data.data() + 4);
	if (width == 0 || height == 0 || width > PngArt::MAX_SIDE || height > PngArt::MAX_SIDE) {
		return(false);
	}

	image.Width = static_cast<int>(width);
	image.Height = static_cast<int>(height);
	layout.Depth = data[8];
	layout.Colour = data[9];
	image.Indexed = layout.Colour == 3;

	if (image.Indexed) {
		layout.Channels = 1;
		return(layout.Depth == 1 || layout.Depth == 2 || layout.Depth == 4 || layout.Depth == 8);
	}
	layout.Channels = (layout.Colour == 6) ? 4 : 3;
	return(layout.Depth == 8 && (layout.Colour == 2 || layout.Colour == 6));
}


static bool Read_Chunks(std::span<std::uint8_t const> file, PngImageStruct & image, PngLayoutStruct & layout)
{
	static std::uint8_t const signature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
	if (file.size() < 8 || std::memcmp(file.data(), signature, 8) != 0) {
		return(false);
	}

	// A chunk is a length, a type, the data and a checksum. The zip has its own checksum.
	std::size_t at = 8;
	while (file.size() - at >= 12) {
		std::size_t const length = Big_32(file.data() + at);
		if (length > file.size() - at - 12) {
			return(false);
		}

		char const * const type = reinterpret_cast<char const *>(file.data() + at + 4);
		std::span<std::uint8_t const> const data = file.subspan(at + 8, length);
		at += length + 12;

		if (std::memcmp(type, "IHDR", 4) == 0 && !Read_Header(data, image, layout)) {
			return(false);
		}
		if (std::memcmp(type, "PLTE", 4) == 0) {
			std::copy_n(data.begin(), std::min(length, image.Palette.size()), image.Palette.begin());
		}
		if (std::memcmp(type, "tRNS", 4) == 0 && image.Indexed) {
			for (std::size_t index = 0; index < std::min(length, image.Clear.size()); index++) {
				image.Clear[index] = data[index] == 0;
			}
		}
		if (std::memcmp(type, "IDAT", 4) == 0) {
			layout.Packed.insert(layout.Packed.end(), data.begin(), data.end());
		}
		if (std::memcmp(type, "IEND", 4) == 0) {
			return(image.Width > 0 && !layout.Packed.empty());
		}
	}
	return(false);
}


// The predictor PNG calls Paeth.
static int Paeth(int left, int up, int corner)
{
	int const guess = left + up - corner;
	int const to_left = std::abs(guess - left);
	int const to_up = std::abs(guess - up);
	int const to_corner = std::abs(guess - corner);

	if (to_left <= to_up && to_left <= to_corner) {
		return(left);
	}
	return(to_up <= to_corner ? up : corner);
}


static bool Unfilter_Row(int filter, std::uint8_t * row, std::uint8_t const * above, std::size_t size, std::size_t step)
{
	if (filter > 4) {
		return(false);
	}

	for (std::size_t index = 0; index < size; index++) {
		int const left = (index >= step) ? row[index - step] : 0;
		int const up = (above != nullptr) ? above[index] : 0;
		int const corner = (above != nullptr && index >= step) ? above[index - step] : 0;
		int const predictions[5] = {0, left, up, (left + up) / 2, Paeth(left, up, corner)};
		row[index] = static_cast<std::uint8_t>(row[index] + predictions[filter]);
	}
	return(true);
}


// One row of samples to one or three bytes a pixel.
static void Store_Row(std::uint8_t const * row, PngLayoutStruct const & layout, int width, std::uint8_t * out)
{
	for (int column = 0; column < width; column++) {
		if (layout.Channels == 1) {
			int const bit = column * layout.Depth;
			int const shift = 8 - layout.Depth - (bit % 8);
			out[column] = static_cast<std::uint8_t>((row[bit / 8] >> shift) & ((1 << layout.Depth) - 1));
			continue;
		}
		std::memcpy(out + column * 3, row + column * layout.Channels, 3);
	}
}


bool PngArt::Decode(std::span<std::uint8_t const> file, PngImageStruct & image, std::string & reason)
{
	image = PngImageStruct();
	PngLayoutStruct layout;
	if (!Read_Chunks(file, image, layout)) {
		reason = "is not a supported PNG";
		return(false);
	}

	std::size_t const bits = static_cast<std::size_t>(image.Width) * layout.Channels * layout.Depth;
	std::size_t const row_size = (bits + 7) / 8;
	std::size_t const step = std::max<std::size_t>(1, layout.Channels * layout.Depth / 8);

	ByteList raw((row_size + 1) * image.Height);
	mz_ulong length = static_cast<mz_ulong>(raw.size());
	if (mz_uncompress(raw.data(), &length, layout.Packed.data(), static_cast<mz_ulong>(layout.Packed.size())) != MZ_OK || length != raw.size()) {
		reason = "has damaged pixel data";
		return(false);
	}

	int const out_channels = image.Indexed ? 1 : 3;
	image.Pixels.resize(static_cast<std::size_t>(image.Width) * image.Height * out_channels);

	std::uint8_t const * above = nullptr;
	for (int y = 0; y < image.Height; y++) {
		std::uint8_t * const line = raw.data() + y * (row_size + 1);
		if (!Unfilter_Row(line[0], line + 1, above, row_size, step)) {
			reason = "uses an unknown filter";
			return(false);
		}
		above = line + 1;
		Store_Row(above, layout, image.Width, image.Pixels.data() + static_cast<std::size_t>(y) * image.Width * out_channels);
	}
	return(true);
}


//----------------------------------------------------------------------------
// PCX writing
//----------------------------------------------------------------------------
static void Put_16(ByteList & out, std::size_t at, int value)
{
	out[at] = static_cast<std::uint8_t>(value & 0xFF);
	out[at + 1] = static_cast<std::uint8_t>((value >> 8) & 0xFF);
}


// PCX run length: a count byte with the top bits set, then the value. A lone
// value in that range needs a count too.
static void Pack_Pcx_Row(ByteList const & row, ByteList & out)
{
	for (std::size_t at = 0; at < row.size();) {
		std::size_t run = 1;
		while (run < 63 && at + run < row.size() && row[at + run] == row[at]) {
			run++;
		}
		if (run > 1 || row[at] >= 0xC0) {
			out.push_back(static_cast<std::uint8_t>(0xC0 | run));
		}
		out.push_back(row[at]);
		at += run;
	}
}


std::vector<std::uint8_t> PngArt::To_Pcx(PngImageStruct const & image)
{
	int const planes = image.Indexed ? 1 : 3;
	int const stride = image.Width + (image.Width & 1);

	ByteList pcx(128, 0);
	pcx[0] = 10;		// Manufacturer
	pcx[1] = 5;			// Version
	pcx[2] = 1;			// Run length coded
	pcx[3] = 8;			// Bits a pixel
	Put_16(pcx, 8, image.Width - 1);
	Put_16(pcx, 10, image.Height - 1);
	pcx[65] = static_cast<std::uint8_t>(planes);
	Put_16(pcx, 66, stride);
	Put_16(pcx, 68, 1);

	ByteList row(stride, 0);
	for (int y = 0; y < image.Height; y++) {
		std::uint8_t const * const source = image.Pixels.data() + static_cast<std::size_t>(y) * image.Width * planes;
		for (int plane = 0; plane < planes; plane++) {
			for (int x = 0; x < image.Width; x++) {
				row[x] = source[x * planes + plane];
			}
			Pack_Pcx_Row(row, pcx);
		}
	}

	if (image.Indexed) {
		pcx.push_back(12);
		pcx.insert(pcx.end(), image.Palette.begin(), image.Palette.end());
	}
	return(pcx);
}


//----------------------------------------------------------------------------
// SHP writing. The header is 8 bytes, then 24 bytes a frame, then the pixels.
//----------------------------------------------------------------------------
static constexpr std::size_t SHP_HEADER = 8;
static constexpr std::size_t SHP_RECORD = 24;
static constexpr int SHP_TRANSPARENT = 0x01;
static constexpr int SHP_RLE = 0x02;


struct ShpFrameStruct
{
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
	bool HasClear = false;
	std::uint8_t Radar[3] = {};
	ByteList Data;
};


static std::uint8_t Shp_Index(PngImageStruct const & image, int x, int y)
{
	std::uint8_t const index = image.Pixels[static_cast<std::size_t>(y) * image.Width + x];
	return(image.Clear[index] ? 0 : index);
}


// Finds the box around the visible pixels and the colour the radar shows.
static void Measure(PngImageStruct const & image, ShpFrameStruct & frame)
{
	int left = image.Width;
	int top = image.Height;
	int right = -1;
	int bottom = -1;
	std::uint64_t total[3] = {};
	std::uint64_t visible = 0;

	for (int y = 0; y < image.Height; y++) {
		for (int x = 0; x < image.Width; x++) {
			std::uint8_t const index = Shp_Index(image, x, y);
			if (index == 0) {
				continue;
			}
			left = std::min(left, x);
			right = std::max(right, x);
			top = std::min(top, y);
			bottom = std::max(bottom, y);
			for (int channel = 0; channel < 3; channel++) {
				total[channel] += image.Palette[index * 3 + channel];
			}
			visible++;
		}
	}

	if (visible == 0) {
		return;
	}
	frame.X = left;
	frame.Y = top;
	frame.Width = right - left + 1;
	frame.Height = bottom - top + 1;
	for (int channel = 0; channel < 3; channel++) {
		frame.Radar[channel] = static_cast<std::uint8_t>(total[channel] / visible);
	}
}


// A row is its own length in two bytes, then pixels. A zero is followed by the
// number of transparent pixels it stands for.
static void Pack_Shp_Row(PngImageStruct const & image, ShpFrameStruct & frame, int y)
{
	std::size_t const start = frame.Data.size();
	frame.Data.resize(start + 2);

	int const end = frame.X + frame.Width;
	for (int x = frame.X; x < end;) {
		std::uint8_t const index = Shp_Index(image, x, y);
		if (index != 0) {
			frame.Data.push_back(index);
			x++;
			continue;
		}
		int run = 1;
		while (run < 255 && x + run < end && Shp_Index(image, x + run, y) == 0) {
			run++;
		}
		frame.Data.push_back(0);
		frame.Data.push_back(static_cast<std::uint8_t>(run));
		frame.HasClear = true;
		x += run;
	}

	Put_16(frame.Data, start, static_cast<int>(frame.Data.size() - start));
}


static ShpFrameStruct Make_Frame(PngImageStruct const & image)
{
	ShpFrameStruct frame;
	Measure(image, frame);
	for (int y = frame.Y; y < frame.Y + frame.Height; y++) {
		Pack_Shp_Row(image, frame, y);
	}
	return(frame);
}


static void Append_Frame(ByteList & shp, std::size_t number, ShpFrameStruct const & frame)
{
	// Pixel data starts on an 8 byte boundary.
	std::size_t offset = 0;
	if (!frame.Data.empty()) {
		offset = (shp.size() + 7) & ~static_cast<std::size_t>(7);
		shp.resize(offset);
		shp.insert(shp.end(), frame.Data.begin(), frame.Data.end());
	}

	std::size_t const record = SHP_HEADER + number * SHP_RECORD;
	Put_16(shp, record, frame.X);
	Put_16(shp, record + 2, frame.Y);
	Put_16(shp, record + 4, frame.Width);
	Put_16(shp, record + 6, frame.Height);
	Put_16(shp, record + 8, SHP_RLE | (frame.HasClear ? SHP_TRANSPARENT : 0));
	Put_16(shp, record + 10, static_cast<int>(std::min<std::size_t>(frame.Data.size(), 0x7FFF)));
	std::copy_n(frame.Radar, 3, shp.begin() + record + 12);
	Put_16(shp, record + 20, static_cast<int>(offset & 0xFFFF));
	Put_16(shp, record + 22, static_cast<int>(offset >> 16));
}


bool PngArt::To_Shp(std::span<PngImageStruct const> frames, std::vector<std::uint8_t> & shp, std::string & reason)
{
	if (frames.empty() || frames.size() > 0x7FFF) {
		reason = "has no usable frame count";
		return(false);
	}

	for (PngImageStruct const & frame : frames) {
		if (!frame.Indexed) {
			reason = "has a frame that is not an indexed PNG";
			return(false);
		}
		if (frame.Width != frames[0].Width || frame.Height != frames[0].Height) {
			reason = "has frames of different sizes";
			return(false);
		}
	}

	shp.assign(SHP_HEADER + frames.size() * SHP_RECORD, 0);
	Put_16(shp, 2, frames[0].Width);
	Put_16(shp, 4, frames[0].Height);
	Put_16(shp, 6, static_cast<int>(frames.size()));

	for (std::size_t number = 0; number < frames.size(); number++) {
		Append_Frame(shp, number, Make_Frame(frames[number]));
	}
	return(true);
}
