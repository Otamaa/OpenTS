/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "staticcompare.h"

#include "_alpha.h"
#include "_zbuffer.h"
#include "abuffer.h"
#include "alphalighting.h"
#include "bgfx_sprite_renderer.hh"
#include "gpudebuglog.h"
#include "zbuffer.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <utility>
#include <vector>


static int const CANVAS_WIDTH = 2048;
static int const CANVAS_HEIGHT = 8192;


struct DrawType
{
	ShapeSourceType Source;
	bool Darken;
	bool Depth;
	int ColorRow;
	int LightRow;
	int Width;
	int Height;
	std::size_t First;		// Into the pixel arrays.
	int X;					// Slot on the canvas.
	int Y;
};


static bool _Enabled = false;
static bool _Armed = false;
static bool _InDraw = false;
static bool _Capturing = false;
// Why a draw could not be compared.
enum SkipType
{
	SKIP_NONE,
	SKIP_NO_ROWS,		// The blitter reached no rows, as when a shape is wholly clipped away.
	SKIP_ALPHA,
	SKIP_DEPTH,
	SKIP_OTHER,			// Missing buffers, uneven rows or no room left on the canvas.
	SKIP_COUNT,
};
static SkipType _Bad = SKIP_NONE;
static DrawType _Draw;
static unsigned short _Mask = 0;

static std::vector<DrawType> _Draws;
static std::vector<std::uint8_t> _Texels;		// Four bytes a pixel, as the atlas holds them.
static std::vector<std::uint16_t> _ColorBefore;
static std::vector<std::uint16_t> _ColorAfter;
static std::vector<std::uint16_t> _DepthBefore;
static std::vector<std::uint16_t> _DepthAfter;
static std::vector<std::uint8_t> _Alpha;

static std::map<std::pair<unsigned short const *, int>, int> _ColorRows;
static std::map<std::pair<int, int>, int> _LightRows;
static std::vector<std::uint16_t> _ColorTables;
static std::vector<std::uint8_t> _LightTables;

static int _Unsupported = 0;
static int _Skipped[SKIP_COUNT] = {};
static int _CursorX = 0;
static int _CursorY = 0;
static int _ShelfHeight = 0;


static void Reset_Frame(void)
{
	_Draws.clear();
	_Texels.clear();
	_ColorBefore.clear();
	_ColorAfter.clear();
	_DepthBefore.clear();
	_DepthAfter.clear();
	_Alpha.clear();
	_ColorRows.clear();
	_LightRows.clear();
	_ColorTables.clear();
	_LightTables.clear();
	_Unsupported = 0;
	std::fill_n(_Skipped, (int)SKIP_COUNT, 0);
	_CursorX = 0;
	_CursorY = 0;
	_ShelfHeight = 0;
}


static void Truncate(std::size_t pixels)
{
	_Texels.resize(pixels * 4);
	_ColorBefore.resize(pixels);
	_ColorAfter.resize(pixels);
	_DepthBefore.resize(pixels);
	_DepthAfter.resize(pixels);
	_Alpha.resize(pixels);
}


void Static_Compare_Enable(bool enabled)
{
	_Enabled = enabled;
}


void Static_Compare_Arm(void)
{
	if (_Enabled && GPU_Debug_Log_Enabled()) {
		Reset_Frame();
		_Armed = true;
	}
}


bool Static_Compare_Armed(void)
{
	return(_Armed);
}


bool Static_Compare_Capturing(void)
{
	return(_Capturing);
}


void Static_Compare_Begin_Draw(ShapeSourceType source, bool supported, bool darken, bool depth,
							   unsigned short const * colors, int levels, int brightness, unsigned short mask)
{
	if (!_Armed) {
		return;
	}
	if (!supported) {
		_Unsupported++;
		return;
	}

	auto const colorkey = std::make_pair(colors, levels);
	auto colorrow = _ColorRows.find(colorkey);
	if (colorrow == _ColorRows.end()) {
		colorrow = _ColorRows.emplace(colorkey, (int)(_ColorTables.size() / 256)).first;
		_ColorTables.insert(_ColorTables.end(), colors, colors + 256 * levels);
	}

	auto const lightkey = std::make_pair(levels, brightness);
	auto lightrow = _LightRows.find(lightkey);
	if (lightrow == _LightRows.end()) {
		lightrow = _LightRows.emplace(lightkey, (int)(_LightTables.size() / 256)).first;
		AlphaLightingRemapClass * remap = AlphaLightingRemapInit.Init(levels);
		unsigned short const * table = remap->Get_Table(brightness);
		for (int value = 0; value < 256; value++) {
			_LightTables.push_back((std::uint8_t)(table[value] >> 8));
		}
		AlphaLightingRemapInit.Deinit(remap);
	}

	_Draw = {source, darken, depth, colorrow->second, lightrow->second, 0, 0, _ColorBefore.size(), 0, 0};
	_Mask = mask;
	_Bad = SKIP_NONE;
	_InDraw = true;
	_Capturing = true;
}


void Static_Compare_Row_Before(void const * source, bool rle, int skip, int width, int rowdepth, short const * depthshape,
							   unsigned short const * dest, unsigned short * depthrow, unsigned short * alpharow)
{
	if (!_Capturing) {
		return;
	}
	if (width <= 0 || depthrow == NULL || alpharow == NULL || (_Draw.Width != 0 && width != _Draw.Width)
			|| _ColorBefore.size() + width > (std::size_t)CANVAS_WIDTH * CANVAS_HEIGHT) {
		_Bad = SKIP_OTHER;
		_Capturing = false;
		return;
	}
	_Draw.Width = width;
	_Draw.Height++;

	// The palette index of each visible pixel, zero where transparent.
	static std::vector<unsigned char> indices;
	indices.assign(width, 0);
	unsigned char const * data = (unsigned char const *)source;
	if (rle) {
		for (int x = 0; x < skip + width; ) {
			unsigned char const value = *data++;
			if (value == 0) {
				x += *data++;
			} else {
				if (x >= skip) {
					indices[x - skip] = value;
				}
				x++;
			}
		}
	} else {
		std::copy(data + skip, data + skip + width, indices.begin());
	}

	for (int x = 0; x < width; x++) {
		unsigned short const alpha = *alpharow;
		int const z = _Draw.Depth ? rowdepth - (depthshape != NULL ? depthshape[x] : 0) : 0;

		bool covered = indices[x] != 0;
		if (covered && z > 65535) {
			covered = false;		// Never nearer than anything stored.
		}
		if (covered && z < 0) {
			_Bad = SKIP_DEPTH;		// The software stores a wrapped value, which is not reproduced.
		}
		if (alpha > 255) {
			_Bad = SKIP_ALPHA;
		}

		_Texels.push_back(indices[x]);
		_Texels.push_back((std::uint8_t)z);
		_Texels.push_back(covered ? 255 : 0);
		_Texels.push_back((std::uint8_t)(z >> 8));
		_ColorBefore.push_back(dest[x]);
		_DepthBefore.push_back(*depthrow);
		_Alpha.push_back((std::uint8_t)alpha);

		depthrow = DepthBuffer->Wrap_Overflow(depthrow + 1);
		alpharow = AlphaBuffer->Wrap_Overflow(alpharow + 1);
	}
}


void Static_Compare_Row_After(unsigned short const * dest, unsigned short * depthrow)
{
	if (!_Capturing) {
		return;
	}
	for (int x = 0; x < _Draw.Width; x++) {
		_ColorAfter.push_back(dest[x]);
		_DepthAfter.push_back(*depthrow);
		depthrow = DepthBuffer->Wrap_Overflow(depthrow + 1);
	}
}


void Static_Compare_End_Draw(void)
{
	if (!_InDraw) {
		return;
	}
	_InDraw = false;
	_Capturing = false;

	if (_CursorX + _Draw.Width > CANVAS_WIDTH) {
		_CursorX = 0;
		_CursorY += _ShelfHeight;
		_ShelfHeight = 0;
	}

	if (_Bad == SKIP_NONE && _Draw.Height == 0) {
		_Bad = SKIP_NO_ROWS;
	} else if (_Bad == SKIP_NONE && (_Draw.Width > CANVAS_WIDTH || _CursorY + _Draw.Height > CANVAS_HEIGHT)) {
		_Bad = SKIP_OTHER;
	}

	if (_Bad != SKIP_NONE) {
		Truncate(_Draw.First);
		_Skipped[_Bad]++;
		return;
	}

	_Draw.X = _CursorX;
	_Draw.Y = _CursorY;
	_CursorX += _Draw.Width;
	_ShelfHeight = std::max(_ShelfHeight, _Draw.Height);
	_Draws.push_back(_Draw);
}


void Static_Compare_End_Frame(void)
{
	if (!_Armed) {
		return;
	}
	_Armed = false;

	if (_Draws.empty()) {
		GPU_Debug_Log("Static compare: nothing captured, %d draws not supported", _Unsupported);
		GPU_Debug_Log("  skipped: %d reached no rows, %d alpha over 255, %d negative depth, %d other",
				  _Skipped[SKIP_NO_ROWS], _Skipped[SKIP_ALPHA], _Skipped[SKIP_DEPTH], _Skipped[SKIP_OTHER]);
		return;
	}

	int const height = _CursorY + _ShelfHeight;
	std::size_t const area = (std::size_t)CANVAS_WIDTH * height;
	std::vector<std::uint8_t> atlas(area * 4, 0);
	std::vector<std::uint16_t> color(area, 0);
	std::vector<std::uint16_t> depth(area, 0);
	std::vector<std::uint8_t> alpha(area, 0);
	std::vector<TerrainQuadType> quads;

	for (DrawType const & draw : _Draws) {
		for (int y = 0; y < draw.Height; y++) {
			std::size_t const from = draw.First + (std::size_t)y * draw.Width;
			std::size_t const to = (std::size_t)(draw.Y + y) * CANVAS_WIDTH + draw.X;
			std::copy_n(&_Texels[from * 4], draw.Width * 4, &atlas[to * 4]);
			std::copy_n(&_ColorBefore[from], draw.Width, &color[to]);
			std::copy_n(&_DepthBefore[from], draw.Width, &depth[to]);
			std::copy_n(&_Alpha[from], draw.Width, &alpha[to]);
		}
		TerrainQuadType quad = {};
		quad.X = draw.X;
		quad.Y = draw.Y;
		quad.Width = draw.Width;
		quad.Height = draw.Height;
		quad.AtlasX = draw.X;
		quad.AtlasY = draw.Y;
		quad.ColorRow = draw.ColorRow;
		quad.LightRow = draw.LightRow;
		quad.DepthTest = draw.Depth;
		quad.StrictDepth = true;
		quad.Darken = draw.Darken;
		quads.push_back(quad);
	}

	TerrainPassType const pass = {
		CANVAS_WIDTH, height,
		color.data(), depth.data(), alpha.data(),
		atlas.data(), CANVAS_WIDTH, height,
		_ColorTables.data(), (int)(_ColorTables.size() / 256),
		_LightTables.data(), (int)(_LightTables.size() / 256),
		quads.data(), quads.size(),
		_Mask,
	};

	std::vector<std::uint16_t> gpucolor(area);
	std::vector<std::uint16_t> gpudepth(area);
	if (!Sprite_Renderer_Run_Terrain_Pass(pass, gpucolor.data(), gpudepth.data())) {
		GPU_Debug_Log("Static compare: the GPU pass could not run on this renderer");
		return;
	}

	int counts[SHAPE_SOURCE_SMUDGE + 1] = {};
	int shadows = 0;
	int badcolor = 0;
	int baddepth = 0;
	std::size_t pixels = 0;
	bool described = false;
	char first[160] = "";

	for (DrawType const & draw : _Draws) {
		counts[draw.Source]++;
		shadows += draw.Darken;
		for (int y = 0; y < draw.Height; y++) {
			for (int x = 0; x < draw.Width; x++) {
				std::size_t const from = draw.First + (std::size_t)y * draw.Width + x;
				std::size_t const to = (std::size_t)(draw.Y + y) * CANVAS_WIDTH + draw.X + x;
				bool const wrongcolor = gpucolor[to] != _ColorAfter[from];
				bool const wrongdepth = gpudepth[to] != _DepthAfter[from];
				badcolor += wrongcolor;
				baddepth += wrongdepth;
				pixels++;
				if (!described && (wrongcolor || wrongdepth)) {
					described = true;
					std::snprintf(first, sizeof(first), "  first: source %d%s%s, color %04X GPU %04X before %04X, depth %04X GPU %04X before %04X",
								  (int)draw.Source, draw.Darken ? " darken" : "", draw.Depth ? " depth" : "",
								  _ColorAfter[from], gpucolor[to], _ColorBefore[from],
								  _DepthAfter[from], gpudepth[to], _DepthBefore[from]);
				}
			}
		}
	}

	GPU_Debug_Log("Static compare: %d terrain object, %d overlay, %d overlay shadow draws (%d darkening)",
				  counts[SHAPE_SOURCE_TERRAIN_OBJECT], counts[SHAPE_SOURCE_OVERLAY], counts[SHAPE_SOURCE_OVERLAY_SHADOW], shadows);
	GPU_Debug_Log("  %d color and %d depth mismatches of %d pixels, %d draws not supported",
				  badcolor, baddepth, (int)pixels, _Unsupported);
	GPU_Debug_Log("  skipped: %d reached no rows, %d alpha over 255, %d negative depth, %d other",
				  _Skipped[SKIP_NO_ROWS], _Skipped[SKIP_ALPHA], _Skipped[SKIP_DEPTH], _Skipped[SKIP_OTHER]);
	if (described) {
		GPU_Debug_Log("%s", first);
	}
}
