/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>


// One rectangle of the terrain atlas, placed in target pixels.
struct TerrainQuadType
{
	int X;
	int Y;
	int Width;
	int Height;
	int AtlasX;
	int AtlasY;
	int ColorRow;
	int LightRow;
	std::uint16_t BaseDepth;
	bool DepthTest;		// Test and write depth, or draw over whatever is there.
	bool StrictDepth;	// Draw only where nearer, not where equal.
	bool KeepDepth;		// Test depth but leave it as it was.
	bool Darken;		// Halve the color underneath, as it stood when this quad's layer began.
	int Blend;			// 25, 50 or 75 percent translucency with the color underneath, else 0.
						// It reads underneath, as Darken does, so it needs a layer the same way.
	int Layer;			// Layers are drawn in turn, from zero. A darkening quad needs a later one
						// than every earlier quad it overlaps.
};


// Everything one offscreen terrain pass reads. Rows are tightly packed.
struct TerrainPassType
{
	int Width;
	int Height;
	std::uint16_t const * Color;		// Width x Height, before the pass.
	std::uint16_t const * Depth;		// Width x Height, before the pass.
	std::uint8_t const * Alpha;			// Width x Height.
	std::uint8_t const * Atlas;			// AtlasWidth x AtlasHeight, 4 bytes per texel.
	int AtlasWidth;
	int AtlasHeight;
	std::uint16_t const * ColorTables;	// 256 x ColorRows.
	int ColorRows;
	std::uint8_t const * LightTables;	// 256 x LightRows.
	int LightRows;
	TerrainQuadType const * Quads;		// In draw order.
	std::size_t QuadCount;
	std::uint16_t DarkenMask;			// Applied to the halved color.
	std::uint16_t QuarterMask;			// Applied to the quartered color.
};


// Debug comparison only: draws the pass offscreen and reads it back, stalling for the GPU
// and advancing bgfx frames. False means nothing was read.
bool Sprite_Renderer_Run_Terrain_Pass(TerrainPassType const & pass, std::uint16_t * color, std::uint16_t * depth);


// The GPU sprite path's renderer side. Callers need no bgfx headers.

// Call after bgfx has started. On failure the path draws nothing.
bool Sprite_Renderer_Init(void);

// Call before bgfx shuts down.
void Sprite_Renderer_Shutdown(void);

// Draws the validation quad at (8, 8) in game pixels. The destination rectangle is where
// the game frame lands in the window, in physical pixels.
void Sprite_Renderer_Draw_Test_Quad(int destx, int desty, int destwidth, int destheight, int framewidth, int frameheight);


// One pixel of an antialiased line: the inputs the software blended.
struct BlendPixelType
{
	int Under[3];		// Red, green and blue of the pixel blended with, 0 to 255.
	int Color[3];		// The line's.
	int Weight;			// For the line's color.
	int UnderWeight;
	int Cov;
	int Channels;		// Bits 0 to 2: blend red, green, blue. Others keep the color under.
};


// Debug comparison only, as above. The shifts are the surface's
// RedLeft, RedRight, GreenLeft and so on. "Left" drops bits and "Right" places the channel.
bool Sprite_Renderer_Run_Blend_Pass(BlendPixelType const * pixels, std::size_t count, int const shifts[6], std::uint16_t * out);
