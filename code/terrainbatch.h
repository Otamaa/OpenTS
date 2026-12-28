/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>


// One ground image. A diamond is 576 packed bytes, rows of 4, 8 up to 48 and back down
// to 4 pixels; otherwise it is Width by Height bytes in which index 0 is transparent.
// Depth has the same layout as Pixels and may be null.
struct TerrainImageClass
{
	std::uint8_t const * Pixels;
	std::uint8_t const * Depth;
	int Width;
	int Height;
	bool Diamond;
};


// Collects one frame of ground tiles for the GPU: an atlas of the images in use, a row
// of colors for each lighting table and two triangles for each tile. Uses no renderer.
class TerrainBatchClass
{
	public:
		static constexpr int ATLAS_SIZE = 2048;
		static constexpr int PALETTE_ROWS = 512;
		static constexpr int DIAMOND_WIDTH = 48;
		static constexpr int DIAMOND_HEIGHT = 23;

		struct VertexClass {
			float X;
			float Y;
			float U;		// Atlas texels.
			float V;
			float Depth;	// Added to the image's depth bytes; smaller is nearer.
			float Row;		// Palette row.
		};

		// Starts a frame. Images stay in the atlas until it fills.
		void Clear(void);

		// colors is the 256 entry 565 table the tile is lit through; it must stay valid
		// until the next Clear. False means the atlas or the palette is full.
		bool Add(TerrainImageClass const & image, int x, int y, int depth, std::uint16_t const * colors);

		std::vector<VertexClass> const & Vertices(void) const {return(Vertex);}

		// RGBA: red is the color index, green the depth byte, blue 255 where covered.
		std::vector<std::uint32_t> const & Atlas(void) const {return(Texels);}
		std::uint32_t Atlas_Version(void) const {return(Version);}

		// BGRA, 256 wide.
		std::vector<std::uint32_t> const & Palette(void) const {return(Colors);}

	private:
		struct SlotClass {
			int X;
			int Y;
		};

		bool Find_Slot(TerrainImageClass const & image, SlotClass & slot);

		std::vector<VertexClass> Vertex;
		std::vector<std::uint32_t> Texels;
		std::vector<std::uint32_t> Colors;
		std::unordered_map<std::uint64_t, SlotClass> Slots;
		std::unordered_map<std::uint16_t const *, int> Rows;
		std::uint32_t Version = 0;
		int ShelfX = 0;
		int ShelfY = 0;
		int ShelfHeight = 0;
		bool Full = false;
};
