/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "terrainbatch.h"

#include <algorithm>
#include <cstddef>


static std::uint64_t Hash_Bytes(std::uint64_t hash, std::uint8_t const * data, std::size_t size)
{
	for (std::size_t index = 0; index < size; index++) {
		hash = (hash ^ data[index]) * 1099511628211ull;
	}
	return(hash);
}


static int Diamond_Row_Width(int row)
{
	int const half = TerrainBatchClass::DIAMOND_HEIGHT / 2;
	return(TerrainBatchClass::DIAMOND_WIDTH - 4 * (row > half ? row - half : half - row));
}


static std::uint32_t Texel(std::uint8_t index, std::uint8_t depth)
{
	return(0xFF000000u | 0x00FF0000u | (static_cast<std::uint32_t>(depth) << 8) | index);
}


void TerrainBatchClass::Clear(void)
{
	Vertex.clear();
	Colors.clear();
	Rows.clear();
	if (Full || Texels.empty()) {
		Texels.assign(static_cast<std::size_t>(ATLAS_SIZE) * ATLAS_SIZE, 0);
		Slots.clear();
		ShelfX = ShelfY = ShelfHeight = 0;
		Full = false;
		Version++;
	}
}


bool TerrainBatchClass::Find_Slot(TerrainImageClass const & image, SlotClass & slot)
{
	int const width = image.Diamond ? DIAMOND_WIDTH : image.Width;
	int const height = image.Diamond ? DIAMOND_HEIGHT : image.Height;
	std::size_t const size = image.Diamond ? 576 : static_cast<std::size_t>(width) * height;

	// Keyed by content, because a freed tile's address can be handed to another tile.
	std::uint64_t key = 14695981039346656037ull;
	key = (key ^ static_cast<std::uint64_t>(width)) * 1099511628211ull;
	key = (key ^ static_cast<std::uint64_t>(height)) * 1099511628211ull;
	key = (key ^ static_cast<std::uint64_t>(image.Diamond)) * 1099511628211ull;
	key = Hash_Bytes(key, image.Pixels, size);
	if (image.Depth != nullptr) {
		key = Hash_Bytes(key, image.Depth, size);
	}

	auto const found = Slots.find(key);
	if (found != Slots.end()) {
		slot = found->second;
		return(true);
	}

	if (ShelfX + width > ATLAS_SIZE) {
		ShelfX = 0;
		ShelfY += ShelfHeight;
		ShelfHeight = 0;
	}
	if (width > ATLAS_SIZE || ShelfY + height > ATLAS_SIZE) {
		Full = true;
		return(false);
	}
	slot = {ShelfX, ShelfY};
	ShelfX += width;
	ShelfHeight = std::max(ShelfHeight, height);

	std::size_t source = 0;
	for (int row = 0; row < height; row++) {
		int const count = image.Diamond ? Diamond_Row_Width(row) : width;
		int const left = (width - count) / 2;
		std::size_t const start = static_cast<std::size_t>(slot.Y + row) * ATLAS_SIZE + slot.X + left;

		for (int column = 0; column < count; column++, source++) {
			std::uint8_t const index = image.Pixels[source];
			if (image.Diamond || index != 0) {
				Texels[start + column] = Texel(index, image.Depth != nullptr ? image.Depth[source] : 0);
			}
		}
	}

	Slots.emplace(key, slot);
	Version++;
	return(true);
}


bool TerrainBatchClass::Add(TerrainImageClass const & image, int x, int y, int depth, std::uint16_t const * colors)
{
	if (image.Pixels == nullptr || colors == nullptr || (!image.Diamond && (image.Width <= 0 || image.Height <= 0))) {
		return(true);
	}

	SlotClass slot;
	if (!Find_Slot(image, slot)) {
		return(false);
	}

	auto const [entry, added] = Rows.try_emplace(colors, static_cast<int>(Rows.size()));
	int const row = entry->second;
	if (added) {
		if (row >= PALETTE_ROWS) {
			Rows.erase(entry);
			return(false);
		}
		for (int index = 0; index < 256; index++) {
			std::uint32_t const pixel = colors[index];
			std::uint32_t const red = ((pixel >> 11) & 0x1F) * 255u / 31u;
			std::uint32_t const green = ((pixel >> 5) & 0x3F) * 255u / 63u;
			std::uint32_t const blue = (pixel & 0x1F) * 255u / 31u;
			Colors.push_back(0xFF000000u | (red << 16) | (green << 8) | blue);
		}
	}

	float const width = static_cast<float>(image.Diamond ? DIAMOND_WIDTH : image.Width);
	float const height = static_cast<float>(image.Diamond ? DIAMOND_HEIGHT : image.Height);
	float const left = static_cast<float>(x);
	float const top = static_cast<float>(y);
	float const u = static_cast<float>(slot.X);
	float const v = static_cast<float>(slot.Y);
	float const d = static_cast<float>(depth);
	float const r = static_cast<float>(row);

	VertexClass const corners[4] = {
		{left, top, u, v, d, r},
		{left + width, top, u + width, v, d, r},
		{left + width, top + height, u + width, v + height, d, r},
		{left, top + height, u, v + height, d, r},
	};
	for (int index : {0, 1, 2, 0, 2, 3}) {
		Vertex.push_back(corners[index]);
	}
	return(true);
}
