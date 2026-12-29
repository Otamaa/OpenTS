/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Only a full redraw is compared, and only the first few of a session, and only with
// DebugGPURendering on. Results go to the GPU report.

#include "always.h"

#include "terraincompare.h"

#include "_alpha.h"
#include "_rect.h"
#include "_zbuffer.h"
#include "abuffer.h"
#include "alphalighting.h"
#include "bgfx_sprite_renderer.hh"
#include "gpudebuglog.h"
#include "isotype.h"
#include "surface.h"
#include "tilerecorder.h"
#include "zbuffer.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <map>
#include <utility>
#include <vector>


static int const COMPARE_LIMIT = 8;
static int const ATLAS_WIDTH = 2048;

static int _Comparisons = 0;
static int _Allowed = COMPARE_LIMIT;
static bool _Armed = false;
static std::vector<std::uint16_t> _ColorBefore;
static std::vector<std::uint16_t> _DepthBefore;


static void Read_Surface(Surface & surface, std::vector<std::uint16_t> & out)
{
	out.resize((std::size_t)TacticalRect.Width * TacticalRect.Height);
	for (int y = 0; y < TacticalRect.Height; y++) {
		void const * row = surface.Lock(Point2D(TacticalRect.X, TacticalRect.Y + y));
		if (row != NULL) {
			std::memcpy(&out[(std::size_t)y * TacticalRect.Width], row, TacticalRect.Width * 2);
			surface.Unlock();
		}
	}
}


// Unrolls one of the ring buffers into tactical view order.
template <typename BufferType>
static void Read_Ring(BufferType & buffer, std::vector<std::uint16_t> & out)
{
	out.resize((std::size_t)TacticalRect.Width * TacticalRect.Height);
	for (int y = 0; y < TacticalRect.Height; y++) {
		unsigned short * entry = buffer.Get_Buffer_Offset(Point2D(TacticalRect.X, y));
		for (int x = 0; x < TacticalRect.Width; x++) {
			out[(std::size_t)y * TacticalRect.Width + x] = *entry;
			entry = buffer.Wrap_Overflow(entry + 1);
		}
	}
}


// Packs the tile pieces into one image, a shelf at a time.
class AtlasClass
{
	public:
		std::vector<std::uint8_t> Texels;
		int Height = 0;

		void Reserve(int width, int height, int & x, int & y)
		{
			if (CursorX + width > ATLAS_WIDTH) {
				CursorX = 0;
				CursorY += ShelfHeight;
				ShelfHeight = 0;
			}
			x = CursorX;
			y = CursorY;
			CursorX += width;
			ShelfHeight = std::max(ShelfHeight, height);
			Height = CursorY + ShelfHeight;
			Texels.resize((std::size_t)ATLAS_WIDTH * Height * 4, 0);
		}

		void Put(int x, int y, unsigned char index, unsigned char depth)
		{
			std::uint8_t * texel = &Texels[((std::size_t)y * ATLAS_WIDTH + x) * 4];
			texel[0] = index;
			texel[1] = depth;
			texel[2] = 255;
		}

	private:
		int CursorX = 0;
		int CursorY = 0;
		int ShelfHeight = 0;
};


struct PieceType
{
	int X;
	int Y;
	int Width;
	int Height;
};


static PieceType Add_Diamond(AtlasClass & atlas, IsoTileRecord const * record)
{
	int start;
	int length;
	int offset;
	PieceType piece = {0, 0, 0, 0};
	while (Iso_Tile_Row(piece.Height, start, length, offset)) {
		piece.Width = std::max(piece.Width, start + length);
		piece.Height++;
	}
	atlas.Reserve(piece.Width, piece.Height, piece.X, piece.Y);

	unsigned char const * pixels = (unsigned char const *)(record + 1);
	unsigned char const * depths = record->IsHasZData ? (unsigned char const *)record + record->ZDataOffset : NULL;
	for (int row = 0; Iso_Tile_Row(row, start, length, offset); row++) {
		for (int i = 0; i < length; i++) {
			atlas.Put(piece.X + start + i, piece.Y + row, pixels[offset + i], depths != NULL ? depths[offset + i] : 0);
		}
	}
	return(piece);
}


static PieceType Add_Extra(AtlasClass & atlas, IsoTileRecord const * record, bool usedepth)
{
	PieceType piece = {0, 0, record->ExtraWidth, record->ExtraHeight};
	atlas.Reserve(piece.Width, piece.Height, piece.X, piece.Y);

	unsigned char const * pixels = (unsigned char const *)record + record->ExtraOffset;
	unsigned char const * depths = usedepth ? (unsigned char const *)record + record->ExtraZOffset : NULL;
	for (int y = 0; y < piece.Height; y++) {
		for (int x = 0; x < piece.Width; x++) {
			int const at = y * piece.Width + x;
			if (pixels[at] != 0) {
				atlas.Put(piece.X + x, piece.Y + y, pixels[at], depths != NULL ? depths[at] : 0);
			}
		}
	}
	return(piece);
}


// Decodes an RLE shape. Each row starts with its own length in bytes, and a zero byte is
// followed by the number of transparent pixels.
static PieceType Add_Shape(AtlasClass & atlas, void const * data, int width, int height)
{
	PieceType piece = {0, 0, width, height};
	atlas.Reserve(width, height, piece.X, piece.Y);

	unsigned char const * row = (unsigned char const *)data;
	for (int y = 0; y < height; y++) {
		unsigned char const * source = row + 2;
		for (int x = 0; x < width; ) {
			unsigned char const value = *source++;
			if (value == 0) {
				x += *source++;
			} else {
				atlas.Put(piece.X + x, piece.Y + y, value, 0);
				x++;
			}
		}
		row += *(unsigned short const *)row;
	}
	return(piece);
}


// An uncompressed shape has one byte per pixel, and zero is transparent.
static PieceType Add_Plain_Shape(AtlasClass & atlas, void const * data, int width, int height)
{
	PieceType piece = {0, 0, width, height};
	atlas.Reserve(width, height, piece.X, piece.Y);

	unsigned char const * source = (unsigned char const *)data;
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++, source++) {
			if (*source != 0) {
				atlas.Put(piece.X + x, piece.Y + y, *source, 0);
			}
		}
	}
	return(piece);
}


// Clips a piece drawn at (x, y) on the screen and appends what survives.
static bool Add_Clipped(std::vector<TerrainQuadType> & quads, TerrainQuadType quad, PieceType const & piece, int x, int y, TileDrawRecordType const & record)
{
	int const left = std::max({x, record.ClipX, TacticalRect.X});
	int const top = std::max({y, record.ClipY, TacticalRect.Y});
	int const right = std::min({x + piece.Width, record.ClipX + record.ClipWidth, TacticalRect.X + TacticalRect.Width});
	int const bottom = std::min({y + piece.Height, record.ClipY + record.ClipHeight, TacticalRect.Y + TacticalRect.Height});
	if (right <= left || bottom <= top) {
		return(false);
	}

	quad.X = left - TacticalRect.X;
	quad.Y = top - TacticalRect.Y;
	quad.Width = right - left;
	quad.Height = bottom - top;
	quad.AtlasX = piece.X + (left - x);
	quad.AtlasY = piece.Y + (top - y);
	quads.push_back(quad);
	return(true);
}


void Terrain_Compare_Allow_One(void)
{
	_Allowed = std::max(_Allowed, _Comparisons + 1);
}


void Terrain_Compare_Begin(Surface & surface)
{
	_Armed = false;
	if (!GPU_Debug_Log_Enabled() || !Tile_Recorder_Is_Recording() || _Comparisons >= _Allowed) {
		return;
	}
	if (surface.Bytes_Per_Pixel() != 2) {
		GPU_Debug_Log("Terrain compare: not run, the surface is not 16 bit");
		return;
	}
	Read_Surface(surface, _ColorBefore);
	Read_Ring(*DepthBuffer, _DepthBefore);
	_Armed = true;
}


void Terrain_Compare_End(Surface & surface)
{
	if (!_Armed) {
		return;
	}
	_Armed = false;
	_Comparisons++;

	std::vector<std::uint16_t> color;
	std::vector<std::uint16_t> depth;
	std::vector<std::uint16_t> alphawords;
	Read_Surface(surface, color);
	Read_Ring(*DepthBuffer, depth);
	Read_Ring(*AlphaBuffer, alphawords);

	std::vector<std::uint8_t> alpha(alphawords.size());
	for (std::size_t i = 0; i < alphawords.size(); i++) {
		if (alphawords[i] > 255) {
			GPU_Debug_Log("Terrain compare: not run, the alpha buffer holds %u", (unsigned)alphawords[i]);
			return;
		}
		alpha[i] = (std::uint8_t)alphawords[i];
	}

	AtlasClass atlas;
	std::map<void const *, PieceType> diamonds;
	std::map<std::pair<void const *, bool>, PieceType> extras;
	std::map<void const *, PieceType> shapes;
	int smudges = 0;
	std::map<std::pair<unsigned short const *, int>, int> colorrows;
	std::map<std::pair<int, int>, int> lightrows;
	std::vector<std::uint16_t> colortables;
	std::vector<std::uint8_t> lighttables;
	std::vector<TerrainQuadType> quads;

	TileDrawRecordType const * records = Tile_Recorder_Records();
	for (std::size_t i = 0; i < Tile_Recorder_Count(); i++) {
		TileDrawRecordType const & record = records[i];
		if (record.Fill || record.DepthOnly || record.Fog) {
			GPU_Debug_Log("Terrain compare: not run, the pass used a fill, depth only or fog draw");
			return;
		}
		IsoTileRecord const * image = (IsoTileRecord const *)record.Image;

		auto const colorkey = std::make_pair(record.Translate, record.IntensityLevels);
		auto colorrow = colorrows.find(colorkey);
		if (colorrow == colorrows.end()) {
			colorrow = colorrows.emplace(colorkey, (int)(colortables.size() / 256)).first;
			colortables.insert(colortables.end(), record.Translate, record.Translate + 256 * record.IntensityLevels);
		}

		auto const lightkey = std::make_pair(record.IntensityLevels, record.Brightness);
		auto lightrow = lightrows.find(lightkey);
		if (lightrow == lightrows.end()) {
			lightrow = lightrows.emplace(lightkey, (int)(lighttables.size() / 256)).first;
			AlphaLightingRemapClass * remap = AlphaLightingRemapInit.Init(record.IntensityLevels);
			unsigned short const * table = remap->Get_Table(record.Brightness);
			for (int value = 0; value < 256; value++) {
				lighttables.push_back((std::uint8_t)(table[value] >> 8));
			}
			AlphaLightingRemapInit.Deinit(remap);
		}

		TerrainQuadType quad = {};
		quad.ColorRow = colorrow->second;
		quad.LightRow = lightrow->second;

		// A smudge neither tests nor writes depth.
		if (record.ShapeWidth > 0) {
			auto shape = shapes.find(record.Image);
			if (shape == shapes.end()) {
				shape = shapes.emplace(record.Image, record.ShapePlain
					? Add_Plain_Shape(atlas, record.Image, record.ShapeWidth, record.ShapeHeight)
					: Add_Shape(atlas, record.Image, record.ShapeWidth, record.ShapeHeight)).first;
			}
			Add_Clipped(quads, quad, shape->second, record.X, record.Y, record);
			smudges++;
			continue;
		}
		quad.BaseDepth = record.BaseDepth;
		quad.DepthTest = record.UseDepth && image->IsHasZData;

		auto diamond = diamonds.find(record.Image);
		if (diamond == diamonds.end()) {
			diamond = diamonds.emplace(record.Image, Add_Diamond(atlas, image)).first;
		}
		bool const drawn = Add_Clipped(quads, quad, diamond->second, record.X, record.Y, record);

		if (image->IsHasExtraData) {
			// A diamond that was clipped away never drops the depth test.
			quad.DepthTest = record.UseDepth && (image->IsHasZData || !drawn);
			auto const key = std::make_pair(record.Image, quad.DepthTest);
			auto extra = extras.find(key);
			if (extra == extras.end()) {
				extra = extras.emplace(key, Add_Extra(atlas, image, quad.DepthTest)).first;
			}
			Add_Clipped(quads, quad, extra->second, image->ExtraX - image->X + record.X, image->ExtraY - image->Y + record.Y, record);
		}
	}

	if (quads.empty()) {
		GPU_Debug_Log("Terrain compare: the pass drew no tiles");
		return;
	}

	TerrainPassType const pass = {
		TacticalRect.Width, TacticalRect.Height,
		_ColorBefore.data(), _DepthBefore.data(), alpha.data(),
		atlas.Texels.data(), ATLAS_WIDTH, atlas.Height,
		colortables.data(), (int)(colortables.size() / 256),
		lighttables.data(), (int)(lighttables.size() / 256),
		quads.data(), quads.size(),
	};

	std::vector<std::uint16_t> gpucolor(color.size());
	std::vector<std::uint16_t> gpudepth(depth.size());
	if (!Sprite_Renderer_Run_Terrain_Pass(pass, gpucolor.data(), gpudepth.data())) {
		GPU_Debug_Log("Terrain compare: the GPU pass could not run on this renderer");
		return;
	}

	int badcolor = 0;
	int baddepth = 0;
	int first = -1;
	for (std::size_t i = 0; i < color.size(); i++) {
		bool const wrongcolor = gpucolor[i] != color[i];
		bool const wrongdepth = gpudepth[i] != depth[i];
		badcolor += wrongcolor;
		baddepth += wrongdepth;
		if (first < 0 && (wrongcolor || wrongdepth)) {
			first = (int)i;
		}
	}

	GPU_Debug_Log("Terrain compare %d: %d tiles, %d color and %d depth mismatches of %d pixels, %d smudges drawn, %d other draws missing",
				_Comparisons, (int)Tile_Recorder_Count() - smudges, badcolor, baddepth, (int)color.size(), smudges, Tile_Recorder_Other_Draws());
	if (first >= 0) {
		GPU_Debug_Log("  first at (%d, %d): color software %04X GPU %04X before %04X, depth software %04X GPU %04X before %04X",
					first % TacticalRect.Width, first / TacticalRect.Width,
					color[first], gpucolor[first], _ColorBefore[first], depth[first], gpudepth[first], _DepthBefore[first]);
	}
	if (_Comparisons == COMPARE_LIMIT) {
		GPU_Debug_Log("Terrain compare: no more automatic runs, use Compare now");
	}
}
