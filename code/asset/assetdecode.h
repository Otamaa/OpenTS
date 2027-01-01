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
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include <string_view>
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

	static bool Is_Hva(View data)
	{
		std::int32_t frames = 0, sections = 0;
		if (!Get(data, 16, frames) || !Get(data, 20, sections)) {
			return(false);
		}
		if (frames <= 0 || frames > 4096 || sections <= 0 || sections > 256) {
			return(false);
		}
		return(data.size() == 24 + (size_t)sections * 16 + (size_t)frames * sections * 48);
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

	// An extension for the content, or "BIN" when nothing matches.
	static char const * Sniff(View data)
	{
		if (Has_Magic(data, 0, "\x89PNG")) return("PNG");
		if (Has_Magic(data, 0, "\xFF\xD8\xFF")) return("JPG");
		if (Has_Magic(data, 0, "OggS")) return("OGG");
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

	// Limbs are placed by their own bounds; no HVA animation is applied.
	static std::vector<Voxel> Vxl_Points(View data)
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
						points.push_back({ place(0, column % size[0]), place(1, column / size[0]), place(2, z), data[read] });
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

	static bool Fits(int width, int height)
	{
		return(width > 0 && height > 0 && width <= MAX_SIDE && height <= MAX_SIDE);
	}
};
