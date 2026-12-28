/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "worldlayer.h"

#include <algorithm>
#include <cstddef>
#include <cstring>


static std::uint16_t const * Row(void const * pixels, int pitch, int y)
{
	return(reinterpret_cast<std::uint16_t const *>(static_cast<char const *>(pixels) + static_cast<std::ptrdiff_t>(pitch) * y));
}


static std::uint32_t Opaque_Color(std::uint16_t pixel)
{
	std::uint32_t const red = ((pixel >> 11) & 0x1F) * 255u / 31u;
	std::uint32_t const green = ((pixel >> 5) & 0x3F) * 255u / 63u;
	std::uint32_t const blue = (pixel & 0x1F) * 255u / 31u;
	return(0xFF000000u | (red << 16) | (green << 8) | blue);
}


void WorldLayerClass::Reset_Marks(int width, int height)
{
	MarkWidth = std::max(width, 0);
	MarkHeight = std::max(height, 0);
	std::size_t const count = static_cast<std::size_t>(MarkWidth) * MarkHeight;
	Marked.assign(count, 0);
	Under.assign(count, 0);
	Before.assign(count, 0);
}


void WorldLayerClass::Begin_Overlay(void const * pixels, int pitch, int width, int height)
{
	if (width != MarkWidth || height != MarkHeight) {
		Reset_Marks(width, height);
	}
	for (int y = 0; y < MarkHeight; y++) {
		std::memcpy(&Before[static_cast<std::size_t>(y) * MarkWidth], Row(pixels, pitch, y), MarkWidth * sizeof(std::uint16_t));
	}
}


void WorldLayerClass::End_Overlay(void const * pixels, int pitch)
{
	for (int y = 0; y < MarkHeight; y++) {
		std::size_t const start = static_cast<std::size_t>(y) * MarkWidth;
		std::uint16_t const * now = Row(pixels, pitch, y);
		if (std::memcmp(&Before[start], now, MarkWidth * sizeof(std::uint16_t)) == 0) {
			continue;
		}
		for (int x = 0; x < MarkWidth; x++) {
			// The first overlay to touch a pixel is the one that saw the battlefield.
			if (now[x] != Before[start + x] && !Marked[start + x]) {
				Marked[start + x] = 1;
				Under[start + x] = Before[start + x];
			}
		}
	}
}


void WorldLayerClass::Capture(void const * frame, int pitch, int width, int height, LayerRectClass const & dest, LayerRectClass const & source, LayerRectClass const & world)
{
	FrameWidth = std::max(width, 0);
	FrameHeight = std::max(height, 0);
	std::size_t const count = static_cast<std::size_t>(FrameWidth) * FrameHeight;
	FrameMarked.assign(count, 0);
	Expected.assign(count, 0);

	int const left = std::max({world.X, dest.X, 0});
	int const top = std::max({world.Y, dest.Y, 0});
	int const right = std::min({world.X + world.Width, dest.X + dest.Width, FrameWidth});
	int const bottom = std::min({world.Y + world.Height, dest.Y + dest.Height, FrameHeight});
	World = {left, top, std::max(right - left, 0), std::max(bottom - top, 0)};

	// The composite column behind each frame column, worked out once for every row.
	std::vector<int> columns(World.Width);
	for (int x = left; x < right; x++) {
		columns[x - left] = source.X + (x - dest.X) * source.Width / dest.Width;
	}

	for (int y = top; y < bottom; y++) {
		std::uint16_t const * row = Row(frame, pitch, y);
		int const sy = source.Y + (y - dest.Y) * source.Height / dest.Height;

		for (int x = left; x < right; x++) {
			int const sx = columns[x - left];
			std::size_t const at = static_cast<std::size_t>(y) * FrameWidth + x;
			Expected[at] = row[x];

			if (sx >= 0 && sy >= 0 && sx < MarkWidth && sy < MarkHeight) {
				std::size_t const from = static_cast<std::size_t>(sy) * MarkWidth + sx;
				if (Marked[from]) {
					FrameMarked[at] = 1;
					Expected[at] = Under[from];
				}
			}
		}
	}
}


LayerRectClass WorldLayerClass::Build(void const * frame, int pitch, int width, int height, std::vector<std::uint32_t> & layer) const
{
	layer.assign(static_cast<std::size_t>(std::max(width, 0)) * std::max(height, 0), 0);
	if (width != FrameWidth || height != FrameHeight) {
		return LayerRectClass{};
	}

	for (int y = World.Y; y < World.Y + World.Height; y++) {
		std::uint16_t const * row = Row(frame, pitch, y);

		for (int x = World.X; x < World.X + World.Width; x++) {
			std::size_t const at = static_cast<std::size_t>(y) * FrameWidth + x;
			// A difference without a mark was drawn after the capture, the cursor for one.
			if (FrameMarked[at] || row[x] != Expected[at]) {
				layer[at] = Opaque_Color(Expected[at]);
			}
		}
	}
	return(World);
}
