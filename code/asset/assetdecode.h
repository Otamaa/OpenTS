/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
#include <string>
#include <utility>
#include <vector>


// Preview decoders. They depend on nothing in the engine and reject malformed input
// by returning an empty picture.
struct AssetDecode
{
	using View = std::span<unsigned char const>;
	using Palette = std::array<std::uint32_t, 256>;		// R in the low byte.

	struct Picture
	{
		int Width = 0;
		int Height = 0;
		std::vector<std::uint32_t> Pixels;
	};

	static constexpr int MAX_SIDE = 2048;

	template<class T>
	static bool Get(View data, size_t at, T & value)
	{
		if (at > data.size() || data.size() - at < sizeof(T)) {
			return(false);
		}
		std::memcpy(&value, data.data() + at, sizeof(T));
		return(true);
	}

	static std::uint32_t Rgb(int r, int g, int b)
	{
		return(0xFF000000u | (std::uint32_t)b << 16 | (std::uint32_t)g << 8 | (std::uint32_t)r);
	}

	// Takes 768 bytes of 6 bit or 8 bit RGB.
	static Palette Make_Palette(View data)
	{
		Palette palette{};
		if (data.size() < 768) {
			return(Grey_Palette());
		}
		int scale = *std::ranges::max_element(data.first(768)) <= 63 ? 4 : 1;
		for (int i = 0; i < 256; i++) {
			palette[i] = Rgb(data[i * 3] * scale, data[i * 3 + 1] * scale, data[i * 3 + 2] * scale);
		}
		return(palette);
	}

	static Palette Grey_Palette(void)
	{
		Palette palette{};
		for (int i = 0; i < 256; i++) {
			palette[i] = Rgb(i, i, i);
		}
		return(palette);
	}

	//------------------------------------------------------------------------
	// Content detection, for mix entries whose name is unknown
	//------------------------------------------------------------------------

	static bool Has_Magic(View data, size_t at, std::string_view magic)
	{
		return(data.size() >= at + magic.size() && std::memcmp(data.data() + at, magic.data(), magic.size()) == 0);
	}

	static bool Is_Mix(View data)
	{
		std::uint16_t first = 0, second = 0, count = 0;
		std::uint32_t body = 0;
		if (!Get(data, 0, first) || !Get(data, 2, second)) {
			return(false);
		}

		// Extended header with a digest or encryption. The rest can't be checked cheaply.
		if (first == 0 && second >= 1 && second <= 3) {
			return(data.size() >= 84);
		}

		size_t const header = (first == 0) ? 4 : 0;
		if ((first == 0 && second != 0) || !Get(data, header, count) || !Get(data, header + 2, body)) {
			return(false);
		}
		return(count != 0 && header + 6 + (size_t)count * 12 + body == data.size());
	}

	static bool Is_Pcx(View data)
	{
		return(data.size() > 128 && data[0] == 10 && data[1] <= 5 && data[2] == 1 && (data[3] == 1 || data[3] == 8));
	}

	// True only for a file of exactly the size its header calls for, for naming unknown entries.
	static bool Is_Hva(View data)
	{
		Hva hva;
		return (Hva_Parse(data, hva) && data.size() == 24 + hva.Sections.size() * 16 + hva.Matrices.size() * 48);
	}

	// Terrain tiles, in the Tiberian Sun or Red Alert 2 cell size.
	static bool Is_Tmp(View data)
	{
		std::int32_t across = 0, down = 0, width = 0, height = 0;
		if (!Get(data, 0, across) || !Get(data, 4, down) || !Get(data, 8, width) || !Get(data, 12, height)) {
			return(false);
		}
		bool const cell = (width == 48 && height == 24) || (width == 60 && height == 30);
		return(cell && across > 0 && across <= 64 && down > 0 && down <= 64);
	}

	// No control bytes in the first few kilobytes.
	static bool Is_Plain_Text(View data)
	{
		View const head = data.first(std::min<size_t>(data.size(), 4096));
		return(!head.empty() && std::ranges::all_of(head, [](unsigned char c) {
			return(c >= 32 || c == '\t' || c == '\r' || c == '\n' || c == 0x1A);
		}));
	}

	static bool Has_Section_Line(View data)
	{
		View const head = data.first(std::min<size_t>(data.size(), 4096));
		bool at_start = true;
		for (unsigned char c : head) {
			if (at_start && c == '[') {
				return(true);
			}
			at_start = (c == '\n') || (at_start && (c == ' ' || c == '\t' || c == '\r'));
		}
		return(false);
	}

	// The format of a WAVE file in words, or empty when the data is not one.
	static std::string Wave_Format(View data)
	{
		if (!Has_Magic(data, 0, "RIFF") || !Has_Magic(data, 8, "WAVE")) {
			return(std::string());
		}

		for (size_t at = 12; data.size() - at >= 8;) {
			std::uint32_t size = 0;
			Get(data, at + 4, size);
			if (Has_Magic(data, at, "fmt ")) {
				std::uint16_t tag = 0, channels = 0, bits = 0;
				std::uint32_t rate = 0;
				if (size < 16 || !Get(data, at + 8, tag) || !Get(data, at + 10, channels)
						|| !Get(data, at + 12, rate) || !Get(data, at + 22, bits)) {
					break;
				}

				// The extensible form names the real format further on.
				if (tag == 0xFFFE && size >= 40) {
					Get(data, at + 32, tag);
				}

				static constexpr std::pair<std::uint16_t, char const *> const names[] = {
					{ 0x0001, "PCM" }, { 0x0002, "MS ADPCM" }, { 0x0003, "float" }, { 0x0006, "A-law" },
					{ 0x0007, "mu-law" }, { 0x0011, "IMA ADPCM" }, { 0x0031, "GSM 6.10" }, { 0x0055, "MP3" }
				};
				std::string text = "format " + std::to_string(tag);
				for (auto const & [known, name] : names) {
					if (known == tag) {
						text = name;
					}
				}
				return("WAVE " + text + ", " + std::to_string(rate) + " Hz, " + std::to_string(channels)
					+ " channel(s), " + std::to_string(bits) + " bit");
			}

			size_t const step = 8 + (size_t)size + (size & 1);
			if (step > data.size() - at) {
				break;
			}
			at += step;
		}
		return("WAVE with no readable format");
	}

	// An extension for the content, or "BIN" when nothing matches.
	static char const * Sniff(View data)
	{
		if (Has_Magic(data, 0, "\x89PNG")) return("PNG");
		if (Has_Magic(data, 0, "\xFF\xD8\xFF")) return("JPG");
		if (Has_Magic(data, 0, "OggS")) return("OGG");
		if (Has_Magic(data, 0, "fLaC")) return("FLAC");
		if (Has_Magic(data, 0, "ID3")) return("MP3");
		if (Has_Magic(data, 0, "GABA")) return("IDX");
		if (Has_Magic(data, 0, "RIFF") && Has_Magic(data, 8, "WAVE")) return("WAV");
		if (Has_Magic(data, 0, "FORM") && Has_Magic(data, 8, "WVQA")) return("VQA");
		if (Has_Magic(data, 0, "Voxel Animation")) return("VXL");
		if (Has_Magic(data, 0, " FSC") && data.size() >= 24) return("CSF");
		if (Has_Magic(data, 0, "XCC by Olaf")) return("DAT");
		if (Is_Mix(data)) return("MIX");
		if (Is_Pcx(data)) return("PCX");
		if (Is_Hva(data)) return("HVA");
		if (Is_Tmp(data)) return("TMP");
		if (Shp_Frames(data) > 0) return("SHP");
		if (data.size() == 768) return("PAL");
		if (Is_Plain_Text(data)) return(Has_Section_Line(data) ? "INI" : "TXT");
		return("BIN");
	}

	//------------------------------------------------------------------------
	// XCC "global mix database.dat"
	//------------------------------------------------------------------------

	// One block per game: a count, then that many name and description string pairs.
	// Calls sink with every name. Stops at the first sign of truncation.
	template<class SINK>
	static void Read_Global_Database(View data, SINK && sink)
	{
		size_t at = 0;
		auto next_string = [&](std::string_view & out) {
			size_t end = at;
			while (end < data.size() && data[end] != 0) {
				end++;
			}
			if (end >= data.size()) {
				return(false);
			}
			out = std::string_view((char const *)data.data() + at, end - at);
			at = end + 1;
			return(true);
		};

		std::int32_t count = 0;
		while (Get(data, at, count) && count >= 0) {
			at += sizeof(count);
			for (std::int32_t index = 0; index < count; index++) {
				std::string_view name, description;
				if (!next_string(name) || !next_string(description)) {
					return;
				}
				sink(name);
			}
		}
	}

	static int Shp_Frames(View data)
	{
		std::uint16_t zero = 1, count = 0;
		if (!Get(data, 0, zero) || zero != 0 || !Get(data, 6, count)) {
			return(0);
		}
		return(8 + (size_t)count * 24 <= data.size() ? count : 0);
	}

	static Picture Shp(View data, int frame, Palette const & palette)
	{
		std::int16_t width = 0, height = 0, x = 0, y = 0, w = 0, h = 0, flags = 0;
		std::int32_t offset = 0;
		if (frame < 0 || frame >= Shp_Frames(data)) {
			return{};
		}

		size_t record = 8 + (size_t)frame * 24;
		Get(data, 2, width);
		Get(data, 4, height);
		Get(data, record, x);
		Get(data, record + 2, y);
		Get(data, record + 4, w);
		Get(data, record + 6, h);
		Get(data, record + 8, flags);
		Get(data, record + 20, offset);
		if (!Fits(width, height) || offset <= 0 || w < 0 || h < 0) {
			return{};
		}

		Picture picture{ width, height, std::vector<std::uint32_t>((size_t)width * height, 0) };
		auto plot = [&](int column, int row, unsigned char color) {
			int px = x + column, py = y + row;
			if (color != 0 && px >= 0 && py >= 0 && px < width && py < height) {
				picture.Pixels[(size_t)py * width + px] = palette[color];
			}
		};

		size_t at = (size_t)offset;
		for (int row = 0; row < h; row++) {
			if ((flags & 0x02) == 0) {
				for (int column = 0; column < w && at < data.size(); column++) {
					plot(column, row, data[at++]);
				}
				continue;
			}

			std::uint16_t length = 0;
			if (!Get(data, at, length) || length < 2 || data.size() - at < length) {
				break;
			}
			size_t end = at + length;
			int column = 0;
			for (size_t read = at + 2; read < end && column < w;) {
				unsigned char color = data[read++];
				if (color != 0) {
					plot(column++, row, color);
				} else if (read < end) {
					column += data[read++];
				}
			}
			at = end;
		}
		return(picture);
	}

	static Picture Pcx(View data)
	{
		std::uint16_t xmin = 0, ymin = 0, xmax = 0, ymax = 0, stride = 0;
		unsigned char planes = 0, depth = 0;
		if (!Get(data, 3, depth) || !Get(data, 4, xmin) || !Get(data, 6, ymin) || !Get(data, 8, xmax)
			|| !Get(data, 10, ymax) || !Get(data, 65, planes) || !Get(data, 66, stride)) {
			return{};
		}

		int width = xmax - xmin + 1, height = ymax - ymin + 1;
		if (data[0] != 10 || depth != 8 || (planes != 1 && planes != 3) || !Fits(width, height) || stride < width) {
			return{};
		}

		std::vector<unsigned char> raw((size_t)stride * planes * height);
		size_t at = 128;
		for (size_t out = 0; out < raw.size() && at < data.size();) {
			unsigned char value = data[at++];
			int run = 1;
			if ((value & 0xC0) == 0xC0 && at < data.size()) {
				run = value & 0x3F;
				value = data[at++];
			}
			while (run-- > 0 && out < raw.size()) {
				raw[out++] = value;
			}
		}

		Palette palette = Grey_Palette();
		if (planes == 1 && data.size() >= 128 + 769 && data[data.size() - 769] == 12) {
			for (int i = 0; i < 256; i++) {
				unsigned char const * rgb = data.data() + data.size() - 768 + i * 3;
				palette[i] = Rgb(rgb[0], rgb[1], rgb[2]);
			}
		}

		Picture picture{ width, height, std::vector<std::uint32_t>((size_t)width * height) };
		for (int y = 0; y < height; y++) {
			unsigned char const * line = raw.data() + (size_t)y * stride * planes;
			for (int x = 0; x < width; x++) {
				picture.Pixels[(size_t)y * width + x] = planes == 1
					? palette[line[x]] : Rgb(line[x], line[stride + x], line[stride * 2 + x]);
			}
		}
		return(picture);
	}

	struct Voxel
	{
		float X, Y, Z;
		unsigned char Color;
	};

	// HVA: one 3x4 transform, row by row, for each section in each frame.
	struct Hva
	{
		std::vector<std::string> Sections;
		int Frames = 0;
		std::vector<std::array<float, 12>> Matrices;	// Frame by frame.

		std::array<float, 12> const & Matrix(int frame, int section) const
		{
			return(Matrices[(size_t)frame * Sections.size() + section]);
		}
	};

	static bool Hva_Parse(View data, Hva & hva)
	{
		static constexpr size_t HEADER = 24, NAME = 16, MATRIX = 48;
		std::int32_t frames = 0, sections = 0;
		hva = Hva();
		if (!Get(data, 16, frames) || !Get(data, 20, sections)
			|| frames <= 0 || sections <= 0 || frames > 4096 || sections > 512
			|| HEADER + (size_t)sections * NAME + (size_t)frames * sections * MATRIX > data.size()) {
			return(false);
		}

		hva.Frames = frames;
		for (int section = 0; section < sections; section++) {
			char const * name = reinterpret_cast<char const *>(data.data()) + HEADER + section * NAME;
			hva.Sections.emplace_back(name, std::find(name, name + NAME, '\0'));
		}
		hva.Matrices.resize((size_t)frames * sections);
		std::memcpy(hva.Matrices.data(), data.data() + HEADER + sections * NAME, hva.Matrices.size() * MATRIX);
		return(true);
	}

	// Limbs are placed by their own bounds, then moved by the motion's frame when one is given.
	static std::vector<Voxel> Vxl_Points(View data, Hva const * motion = nullptr, int frame = 0)
	{
		static constexpr size_t HEADER = 802, LIMB = 28, TAILER = 92;
		std::uint32_t limbs = 0, tailers = 0, bodysize = 0;
		std::vector<Voxel> points;

		if (data.size() < HEADER || std::memcmp(data.data(), "Voxel Animation", 15) != 0
			|| !Get(data, 20, limbs) || !Get(data, 24, tailers) || !Get(data, 28, bodysize)
			|| limbs > 512 || tailers > 512) {
			return(points);
		}

		size_t body = HEADER + limbs * LIMB;
		size_t tail = body + bodysize;
		if (tail > data.size() || data.size() - tail < tailers * TAILER) {
			return(points);
		}

		for (std::uint32_t limb = 0; limb < tailers; limb++) {
			size_t at = tail + limb * TAILER;
			std::uint32_t starts = 0, spans = 0;
			float bounds[6] = {};
			unsigned char size[3] = {};
			Get(data, at, starts);
			Get(data, at + 8, spans);
			Get(data, at + 64, bounds);
			Get(data, at + 88, size);
			if (size[0] == 0 || size[1] == 0 || size[2] == 0) {
				continue;
			}

			// The game scales every limb's translation by the first limb's scale.
			float scale = 1.0f;
			Get(data, tail + 12, scale);
			bool const moved = motion != nullptr && limb < motion->Sections.size() && frame >= 0 && frame < motion->Frames;

			auto place = [&](int axis, int cell) {
				return(bounds[axis] + (cell + 0.5f) * (bounds[axis + 3] - bounds[axis]) / size[axis]);
			};

			for (int column = 0; column < size[0] * size[1]; column++) {
				std::int32_t start = -1;
				if (!Get(data, body + starts + column * 4, start) || start < 0) {
					continue;
				}

				size_t read = body + (size_t)spans + (size_t)start;
				for (int z = 0; z < size[2] && read + 2 <= tail;) {
					z += data[read++];
					int count = data[read++];
					for (int i = 0; i < count && read + 2 <= tail; i++, z++, read += 2) {
						Voxel voxel{ place(0, column % size[0]), place(1, column / size[0]), place(2, z), data[read] };
						if (moved) {
							std::array<float, 12> const & m = motion->Matrix(frame, (int)limb);
							voxel = { m[0] * voxel.X + m[1] * voxel.Y + m[2] * voxel.Z + m[3] * scale,
									m[4] * voxel.X + m[5] * voxel.Y + m[6] * voxel.Z + m[7] * scale,
									m[8] * voxel.X + m[9] * voxel.Y + m[10] * voxel.Z + m[11] * scale, voxel.Color };
						}
						points.push_back(voxel);
					}
					read++;		// The count is stored again after the run.
				}
			}
		}
		return(points);
	}

	static Picture Vxl(std::vector<Voxel> const & points, Palette const & palette, float yaw, float pitch, int side)
	{
		if (points.empty() || !Fits(side, side)) {
			return{};
		}

		float low[3] = { 1e30f, 1e30f, 1e30f }, high[3] = { -1e30f, -1e30f, -1e30f };
		for (Voxel const & voxel : points) {
			float const at[3] = { voxel.X, voxel.Y, voxel.Z };
			for (int i = 0; i < 3; i++) {
				low[i] = std::min(low[i], at[i]);
				high[i] = std::max(high[i], at[i]);
			}
		}

		float radius = std::max(1.0f, 0.5f * std::hypot(high[0] - low[0], high[1] - low[1], high[2] - low[2]));
		float scale = (side * 0.45f) / radius;
		float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
		int dot = std::max(1, (int)std::ceil(scale));

		Picture picture{ side, side, std::vector<std::uint32_t>((size_t)side * side, 0) };
		std::vector<float> depth((size_t)side * side, 1e30f);

		for (Voxel const & voxel : points) {
			float x = voxel.X - (low[0] + high[0]) * 0.5f;
			float y = voxel.Y - (low[1] + high[1]) * 0.5f;
			float z = voxel.Z - (low[2] + high[2]) * 0.5f;
			float rx = x * cy - y * sy;
			float ry = x * sy + y * cy;
			float up = z * cp + ry * sp;
			float away = ry * cp - z * sp;
			int px = (int)(side * 0.5f + rx * scale);
			int py = (int)(side * 0.5f - up * scale);

			for (int row = std::max(py, 0); row < std::min(py + dot, side); row++) {
				for (int col = std::max(px, 0); col < std::min(px + dot, side); col++) {
					size_t cell = (size_t)row * side + col;
					if (away < depth[cell]) {
						depth[cell] = away;
						picture.Pixels[cell] = palette[voxel.Color];
					}
				}
			}
		}
		return(picture);
	}

	// TMP: an isometric tile set. A grid of sub-tiles, each a diamond of pixels and depth,
	// some with an extra image standing above. The layout follows IsoTileSet and IsoTileRecord.
	struct TmpTile
	{
		bool Present = false;
		int X = 0, Y = 0;
		int ExtraX = 0, ExtraY = 0, ExtraWidth = 0, ExtraHeight = 0;
		size_t Pixels = 0, Depth = 0, Extra = 0, ExtraDepth = 0;	// File offsets; 0 if absent.
		int Level = 0, LandType = 0, RampType = 0;
	};

	struct TmpSet
	{
		int Columns = 0, Rows = 0;		// In sub-tiles.
		int Width = 0, Height = 0;		// Of one sub-tile.
		std::vector<TmpTile> Tiles;
	};

	static bool Tmp_Parse(View data, TmpSet & set)
	{
		static constexpr size_t HEADER = 16, RECORD = 52;
		set = TmpSet();
		std::int32_t columns = 0, rows = 0, width = 0, height = 0;
		if (!Get(data, 0, columns) || !Get(data, 4, rows) || !Get(data, 8, width) || !Get(data, 12, height)
			|| columns < 1 || columns > 64 || rows < 1 || rows > 64
			|| (width != 48 && width != 60) || height != width / 2) {
			return(false);
		}

		size_t const count = (size_t)columns * rows;
		size_t const diamond = (size_t)width * height / 2;
		if (data.size() < HEADER + count * 4) {
			return(false);
		}

		// A run of bytes inside the file, or 0.
		auto inside = [&](size_t base, std::int32_t offset, size_t length) {
			size_t const at = base + (size_t)offset;
			return(offset > 0 && at <= data.size() && data.size() - at >= length ? at : (size_t)0);
		};

		set = { columns, rows, width, height, std::vector<TmpTile>(count) };
		bool any = false;
		for (size_t index = 0; index < count; index++) {
			std::int32_t offset = 0;
			Get(data, HEADER + index * 4, offset);
			if (offset == 0) {
				continue;
			}
			if (offset < (std::int64_t)(HEADER + count * 4) || (size_t)offset > data.size() || data.size() - offset < RECORD + diamond) {
				set = TmpSet();
				return(false);
			}

			size_t const record = (size_t)offset;
			std::int32_t field[9] = {};		// X, Y, extra, depth, extra depth, extra X, Y, width, height.
			std::uint32_t flags = 0;
			Get(data, record, field);
			Get(data, record + 36, flags);

			TmpTile & tile = set.Tiles[index];
			tile.Present = true;
			tile.X = field[0];
			tile.Y = field[1];
			tile.Level = data[record + 40];
			tile.LandType = data[record + 41];
			tile.RampType = data[record + 42];
			tile.Pixels = record + RECORD;
			if ((flags & 0x02) != 0) {
				tile.Depth = inside(record, field[3], diamond);
			}
			if ((flags & 0x01) != 0 && Fits(field[7], field[8])) {
				size_t const area = (size_t)field[7] * field[8];
				tile.Extra = inside(record, field[2], area);
				if (tile.Extra != 0) {
					tile.ExtraX = field[5];
					tile.ExtraY = field[6];
					tile.ExtraWidth = field[7];
					tile.ExtraHeight = field[8];
					tile.ExtraDepth = inside(record, field[4], area);
				}
			}
			any = true;
		}
		if (!any) {
			set = TmpSet();
		}
		return(any);
	}

	// Draws one sub-tile, or the whole set when only is negative. Depth shows the depth bytes
	// as grey in place of the colors.
	static Picture Tmp(View data, Palette const & palette, int only = -1, bool extras = true, bool depth = false)
	{
		TmpSet set;
		if (!Tmp_Parse(data, set) || only >= (int)set.Tiles.size()) {
			return{};
		}

		// Each height level lifts a sub-tile by half a tile.
		auto lift = [&](TmpTile const & tile) { return((std::int64_t)tile.Level * (set.Height / 2)); };

		std::int64_t left = INT64_MAX, top = INT64_MAX, right = INT64_MIN, bottom = INT64_MIN;
		auto cover = [&](std::int64_t x, std::int64_t y, int w, int h) {
			left = std::min(left, x);
			top = std::min(top, y);
			right = std::max(right, x + w);
			bottom = std::max(bottom, y + h);
		};
		for (int index = 0; index < (int)set.Tiles.size(); index++) {
			TmpTile const & tile = set.Tiles[index];
			if (tile.Present && (only < 0 || only == index)) {
				cover(tile.X, tile.Y - lift(tile), set.Width, set.Height);
				if (extras && tile.Extra != 0) {
					cover(tile.ExtraX, tile.ExtraY - lift(tile), tile.ExtraWidth, tile.ExtraHeight);
				}
			}
		}
		if (left == INT64_MAX || right - left > MAX_SIDE || bottom - top > MAX_SIDE) {
			return{};
		}

		int const width = (int)(right - left), height = (int)(bottom - top);
		Picture picture{ width, height, std::vector<std::uint32_t>((size_t)width * height, 0) };
		auto plot = [&](std::int64_t x, std::int64_t y, unsigned char value) {
			picture.Pixels[(size_t)((y - top) * width + (x - left))] = depth ? Rgb(value, value, value) : palette[value];
		};

		for (int index = 0; index < (int)set.Tiles.size(); index++) {
			TmpTile const & tile = set.Tiles[index];
			if (!tile.Present || (only >= 0 && only != index)) {
				continue;
			}

			size_t const source = depth ? tile.Depth : tile.Pixels;
			size_t read = source;
			for (int row = 0; source != 0 && row < set.Height - 1; row++) {
				int const span = 4 * (row < set.Height / 2 ? row + 1 : set.Height - 1 - row);
				for (int column = (set.Width - span) / 2, end = column + span; column < end; column++, read++) {
					if (depth || data[read] != 0) {
						plot((std::int64_t)tile.X + column, tile.Y - lift(tile) + row, data[read]);
					}
				}
			}

			size_t const above = depth ? tile.ExtraDepth : tile.Extra;
			if (extras && tile.Extra != 0 && above != 0) {
				for (int row = 0; row < tile.ExtraHeight; row++) {
					for (int column = 0; column < tile.ExtraWidth; column++) {
						size_t const at = (size_t)row * tile.ExtraWidth + column;
						// The color image says which pixels the extra covers.
						if (data[tile.Extra + at] != 0) {
							plot((std::int64_t)tile.ExtraX + column, tile.ExtraY - lift(tile) + row, data[above + at]);
						}
					}
				}
			}
		}
		return(picture);
	}

	static bool Fits(int width, int height)
	{
		return(width > 0 && height > 0 && width <= MAX_SIDE && height <= MAX_SIDE);
	}
};
