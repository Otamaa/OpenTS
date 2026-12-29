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


// One terrain tile draw, with the inputs the software blitter resolved for it. The
// pointers are borrowed and are valid only until the next pass begins.
struct alignas(64) TileDrawRecordType
{
	void const * Image;						// The subtile's IsoTileRecord.
	unsigned short const * Translate;		// The drawer's color table.
	int X;
	int Y;
	int ClipX;
	int ClipY;
	int ClipWidth;
	int ClipHeight;
	int Brightness;
	int IntensityLevels;
	unsigned short BaseDepth;				// Meaningful only when UseDepth is set.
	// As passed in. The blitter drops it for an image without Z data only when the
	// diamond survives clipping, so a clipped-out tile's extra image still tests depth.
	bool UseDepth;
	bool Fill;
	bool DepthOnly;
	bool Fog;

	// Set only for a smudge, where Image is its first row, RLE unless ShapePlain is set, X and Y are its top left
	// on the screen and Brightness is the light it was drawn with.
	int ShapeWidth;
	int ShapeHeight;
	bool ShapePlain;
};


// Draws are kept only between Begin and End, and only while recording is enabled.
void Tile_Recorder_Enable(bool enabled);
void Tile_Recorder_Begin_Pass(void);
void Tile_Recorder_End_Pass(void);
bool Tile_Recorder_Is_Recording(void);
void Tile_Recorder_Add(TileDrawRecordType const & record);

// The last pass's draws, in the order the software renderer made them.
TileDrawRecordType const * Tile_Recorder_Records(void);
std::size_t Tile_Recorder_Count(void);


// Draws made during the pass that the GPU path cannot reproduce.
void Tile_Recorder_Note_Other_Draw(void);
int Tile_Recorder_Other_Draws(void);

// Describes one row of the software blitter's tile diamond: the first column, the pixel
// count and the offset of the row's first pixel in the tile data. False past the last row.
// Valid once a tile has been drawn.
bool Iso_Tile_Row(int row, int & start, int & length, int & offset);
