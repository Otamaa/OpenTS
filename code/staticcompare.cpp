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
#include "depthshape.h"
#include "gpudebuglog.h"
#include "staticgeometry.h"
#include "surface.h"
#include "zbuffer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <map>
#include <utility>
#include <vector>


static int const CANVAS_WIDTH = 2048;
static int const CANVAS_HEIGHT = 8192;
static int const LAYER_LIMIT = 128;


struct DrawType
{
	ShapeSourceType Source;
	bool Pixel;				// A single effect pixel rather than a shape.
	bool Line;				// The pixel belongs to a shaded line.
	bool Darken;
	bool Depth;
	bool KeepDepth;
	int Blend;
	int ColorRow;
	int LightRow;
	int Width;
	int Height;
	std::size_t First;		// Into the pixel arrays.
	int X;					// Slot on the canvas.
	int Y;
	int ScreenX;			// Where the GPU path puts it on the surface.
	int ScreenY;
};


static bool _Statics = false;
static bool _Animated = false;
static bool _Effects = false;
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
	SKIP_GEOMETRY,		// Counted and reported apart.
	SKIP_COUNT,
};
static SkipType _Bad = SKIP_NONE;
static DrawType _Draw;
static unsigned short _Mask = 0;
static unsigned short _QuarterMask = 0;
static int _HiddenPixels = 0;
static bool _Waiting = false;
static bool _InLaser = false;
static int _Lasers = 0;
static int _LaserPixels = 0;
static std::vector<BlendPixelType> _Blends;
static std::vector<std::uint16_t> _BlendWant;
static int _BlendShifts[6] = {};
static int _NarrowDraws = 0;
static std::map<int, int> _SolidRows;		// A color to its one color table.
static std::uint8_t _Remap[256];			// Identity unless the draw recolors.

static std::vector<DrawType> _Draws;
static std::vector<std::uint8_t> _Texels;		// Four bytes a pixel, as the atlas holds them.
static std::vector<std::uint16_t> _ColorBefore;
static std::vector<std::uint16_t> _ColorAfter;
static std::vector<std::uint16_t> _DepthBefore;
static std::vector<std::uint16_t> _DepthAfter;
static std::vector<std::uint8_t> _Alpha;

// The draw in progress: the GPU path's own geometry, and what the blitter was seen to do.
static StaticDrawRequestType _Request;
static StaticGeometryType _Geometry;
static bool _Visible = false;
static unsigned short const * _ExpectedDest = NULL;
static unsigned short const * _SeenDest = NULL;
static std::vector<int> _SeenDepth;
static std::vector<short> _SeenShape;

static int _Misplaced = 0;
static char _FirstMisplaced[200] = "";

static std::map<std::pair<unsigned short const *, int>, int> _ColorRows;
static std::map<std::pair<int, int>, int> _LightRows;
static std::vector<std::uint16_t> _ColorTables;
static std::vector<std::uint8_t> _LightTables;

static int _Unsupported = 0;
static int _Skipped[SKIP_COUNT] = {};
static int _CursorX = 0;
static int _CursorY = 0;
static int _ShelfHeight = 0;


static bool Place(DrawType & draw);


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
	_HiddenPixels = 0;
	_Lasers = 0;
	_LaserPixels = 0;
	_Blends.clear();
	_BlendWant.clear();
	_NarrowDraws = 0;
	_SolidRows.clear();
	_Misplaced = 0;
	_FirstMisplaced[0] = 0;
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


void Static_Compare_Enable(bool statics, bool animated, bool effects)
{
	_Statics = statics;
	_Animated = animated;
	_Effects = effects;
}


void Static_Compare_Wait_For_Particles(void)
{
	if (!_Effects || !GPU_Debug_Log_Enabled()) {
		GPU_Debug_Log("Static compare: set GpuEffects=yes to wait for effects");
		return;
	}
	Reset_Frame();
	_Armed = true;
	_Waiting = true;
	GPU_Debug_Log("Static compare: waiting for a laser");
}


void Static_Compare_Arm(void)
{
	_Waiting = false;		// Asking for this frame ends any wait.
	if ((_Statics || _Animated || _Effects) && GPU_Debug_Log_Enabled()) {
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


void Static_Compare_Begin_Draw(ShapeSourceType source, bool supported, StaticRuleType const & rule, StaticDrawRequestType const & request,
							   unsigned short const * colors, int levels, int brightness, unsigned short mask)
{
	if (!_Armed || !(source >= SHAPE_SOURCE_ANIM ? _Animated : _Statics)) {
		return;
	}
	if (request.Target->Bytes_Per_Pixel() != 2) {
		_NarrowDraws++;
		return;
	}
	if (!supported || DepthBuffer == NULL) {
		_Unsupported++;
		return;
	}

	ZGradStruct const & gradient = ZGradients[request.ZGrad];
	StaticGeometryInputType const input = {
		request.WindowX, request.WindowY, request.WindowWidth, request.WindowHeight,
		request.X, request.Y, request.Width, request.Height,
		request.ZDepth, DepthBuffer->Get_Scroll_Delta(0), DepthBuffer->Get_Bounds().Y,
		request.RLE, request.DepthShape != NULL,
		gradient.LineIncrement, gradient.StepDenominator, gradient.StepNumerator, gradient.WrapIncrement, gradient.IsTopDown,
	};
	_Request = request;
	_Visible = Static_Geometry(input, _Geometry);
	_ExpectedDest = NULL;
	_SeenDest = NULL;
	_SeenDepth.clear();
	_SeenShape.clear();
	if (_Visible) {
		unsigned char const * base = (unsigned char const *)request.Target->Lock();
		if (base != NULL) {
			_ExpectedDest = (unsigned short const *)(base + _Geometry.Y * request.Target->Stride()) + _Geometry.X;
			request.Target->Unlock();
		}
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

	for (int i = 0; i < 256; i++) {
		_Remap[i] = rule.Remap != NULL ? rule.Remap[i] : (std::uint8_t)i;
	}

	_Draw = {source, false, false, rule.Darken, rule.Depth, rule.KeepDepth, rule.Blend, colorrow->second, lightrow->second, 0, 0, _ColorBefore.size(), 0, 0, 0, 0};
	_Mask = mask;
	_QuarterMask = rule.QuarterMask;
	_Bad = SKIP_NONE;
	_InDraw = true;
	_Capturing = true;
}


void Static_Compare_Row_Before(void const *, bool, int, int width, int rowdepth, short const * depthshape,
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
	if (_Draw.Height == 0) {
		_SeenDest = dest;
	}
	_Draw.Width = width;
	_Draw.Height++;
	_SeenDepth.push_back(rowdepth);

	for (int x = 0; x < width; x++) {
		unsigned short const alpha = *alpharow;
		if (alpha > 255) {
			_Bad = SKIP_ALPHA;
		}
		_SeenShape.push_back(depthshape != NULL ? depthshape[x] : 0);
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


// Appends the atlas texels for the draw in progress, built without reference to what the
// blitter did, and checks its geometry against the blitter's.
static void Build_Draw(void)
{
	int const width = _Geometry.Width;
	bool matches = _Draw.Width == width && _Draw.Height == _Geometry.Height && _SeenDest == _ExpectedDest;
	char const * what = "size or position";

	unsigned char const * row = (unsigned char const *)_Request.Data;
	if (_Request.RLE) {
		for (int y = 0; y < _Geometry.Top; y++) {
			row += *(unsigned short const *)row;
		}
	}

	static std::vector<unsigned char> indices;
	static std::vector<short> shape;
	static std::vector<short> scratch;

	for (int y = 0; matches && y < _Geometry.Height; y++) {
		indices.assign(width, 0);
		if (_Request.RLE) {
			unsigned char const * data = row + 2;
			for (int x = 0; x < _Geometry.Left + width; ) {
				unsigned char const value = *data++;
				if (value == 0) {
					x += *data++;
				} else {
					if (x >= _Geometry.Left) {
						indices[x - _Geometry.Left] = value;
					}
					x++;
				}
			}
			row += *(unsigned short const *)row;
		} else {
			unsigned char const * data = row + (std::size_t)(_Geometry.Top + y) * _Request.Width + _Geometry.Left;
			std::copy(data, data + width, indices.begin());
		}

		shape.assign(width, 0);
		if (_Request.RLE && _Request.DepthShape != NULL) {
			scratch.assign(width, 0);
			short const * values = _Request.DepthShape->Row(_Request.DepthShapeX + _Geometry.Left, _Request.DepthShapeY + _Geometry.Top + y, width, scratch.data());
			std::copy(values, values + width, shape.begin());
		}

		int const rowdepth = _Geometry.RowDepth[y];
		if (rowdepth != _SeenDepth[y]) {
			matches = false;
			what = "row depth";
		} else if (!std::equal(shape.begin(), shape.end(), _SeenShape.begin() + (std::size_t)y * width)) {
			matches = false;
			what = "depth shape";
		}

		for (int x = 0; x < width; x++) {
			int const z = _Draw.Depth ? rowdepth - shape[x] : 0;
			bool covered = indices[x] != 0;
			if (covered && z > 65535) {
				covered = false;		// Never nearer than anything stored.
			}
			if (covered && z < 0) {
				_Bad = SKIP_DEPTH;		// The software stores a wrapped value, which is not reproduced.
			}
			_Texels.push_back(_Remap[indices[x]]);
			_Texels.push_back((std::uint8_t)z);
			_Texels.push_back(covered ? 255 : 0);
			_Texels.push_back((std::uint8_t)(z >> 8));
		}
	}

	if (!matches) {
		if (_Misplaced++ == 0) {
			std::snprintf(_FirstMisplaced, sizeof(_FirstMisplaced),
						  "  first geometry difference: %s, source %d %s zgrad %d, size %dx%d (software %dx%d), row depth %d (software %d)",
						  what, (int)_Draw.Source, _Request.RLE ? "RLE" : "plain", _Request.ZGrad,
						  _Geometry.Width, _Geometry.Height, _Draw.Width, _Draw.Height,
						  _Geometry.RowDepth.empty() ? 0 : _Geometry.RowDepth[0], _SeenDepth.empty() ? 0 : _SeenDepth[0]);
		}

		// A draw with wrong geometry has no texels to compare.
		_Bad = SKIP_GEOMETRY;
	}
}


// Gives the draw a slot on the canvas.
static bool Place(DrawType & draw)
{
	if (_CursorX + draw.Width > CANVAS_WIDTH) {
		_CursorX = 0;
		_CursorY += _ShelfHeight;
		_ShelfHeight = 0;
	}
	if (draw.Width > CANVAS_WIDTH || _CursorY + draw.Height > CANVAS_HEIGHT) {
		return(false);
	}
	draw.X = _CursorX;
	draw.Y = _CursorY;
	_CursorX += draw.Width;
	_ShelfHeight = std::max(_ShelfHeight, draw.Height);
	return(true);
}


void Static_Compare_End_Draw(void)
{
	if (!_InDraw) {
		return;
	}
	_InDraw = false;
	_Capturing = false;

	if (_Bad == SKIP_NONE && _Draw.Height == 0 && !_Visible) {
		_Bad = SKIP_NO_ROWS;
	}
	if (_Bad == SKIP_NONE) {
		if (_Visible) {
			Build_Draw();
		} else {
			_Misplaced++;
			_Bad = SKIP_GEOMETRY;
		}
	}

	_Draw.ScreenX = _Geometry.X;
	_Draw.ScreenY = _Geometry.Y;
	if (_Bad == SKIP_NONE && !Place(_Draw)) {
		_Bad = SKIP_OTHER;
	}

	if (_Bad != SKIP_NONE) {
		Truncate(_Draw.First);
		if (_Bad != SKIP_GEOMETRY) {
			_Skipped[_Bad]++;
		}
		return;
	}

	_Draws.push_back(_Draw);
}


// Replays every draw in order where it lands on the surface, and compares one picture. The
// expected picture is chained from the captures: where a draw did not find what the one
// before it left, something else drew there, and the pixel is left out.
static void Compare_In_Order(std::vector<std::uint8_t> const & atlas, int atlasheight)
{
	int width = 1;
	int height = 1;
	for (DrawType const & draw : _Draws) {
		width = std::max(width, draw.ScreenX + draw.Width);
		height = std::max(height, draw.ScreenY + draw.Height);
	}

	std::size_t const area = (std::size_t)width * height;
	std::vector<std::uint16_t> color(area, 0);
	std::vector<std::uint16_t> depth(area, 0xFFFF);
	std::vector<std::uint8_t> alpha(area, 0);
	std::vector<std::uint16_t> wantcolor(area, 0);
	std::vector<std::uint16_t> wantdepth(area, 0xFFFF);
	std::vector<std::uint8_t> seen(area, 0);
	std::vector<std::uint8_t> foreign(area, 0);
	std::vector<int> written(area, -1);		// The last layer to cover each pixel.
	std::vector<TerrainQuadType> quads;
	int layers = 1;

	for (DrawType const & draw : _Draws) {
		int layer = 0;
		for (int y = 0; y < draw.Height; y++) {
			for (int x = 0; x < draw.Width; x++) {
				std::size_t const from = draw.First + (std::size_t)y * draw.Width + x;
				std::size_t const at = (std::size_t)(draw.ScreenY + y) * width + draw.ScreenX + x;
				if (!seen[at]) {
					seen[at] = 1;
					color[at] = _ColorBefore[from];
					depth[at] = _DepthBefore[from];
					alpha[at] = _Alpha[from];
				} else if (wantcolor[at] != _ColorBefore[from] || wantdepth[at] != _DepthBefore[from] || alpha[at] != _Alpha[from]) {
					foreign[at] = 1;
				}
				wantcolor[at] = _ColorAfter[from];
				wantdepth[at] = _DepthAfter[from];
				if (_Texels[from * 4 + 2] != 0 && written[at] >= 0) {
					layer = std::max(layer, written[at] + (draw.Darken || draw.Blend != 0 ? 1 : 0));
				}
			}
		}
		for (int y = 0; y < draw.Height; y++) {
			for (int x = 0; x < draw.Width; x++) {
				if (_Texels[(draw.First + (std::size_t)y * draw.Width + x) * 4 + 2] != 0) {
					written[(std::size_t)(draw.ScreenY + y) * width + draw.ScreenX + x] = layer;
				}
			}
		}
		layers = std::max(layers, layer + 1);

		TerrainQuadType quad = {};
		quad.X = draw.ScreenX;
		quad.Y = draw.ScreenY;
		quad.Width = draw.Width;
		quad.Height = draw.Height;
		quad.AtlasX = draw.X;
		quad.AtlasY = draw.Y;
		quad.ColorRow = draw.ColorRow;
		quad.LightRow = draw.LightRow;
		quad.DepthTest = draw.Depth;
		quad.StrictDepth = true;
		quad.KeepDepth = draw.KeepDepth;
		quad.Darken = draw.Darken;
		quad.Blend = draw.Blend;
		quad.Layer = layer;
		quads.push_back(quad);
	}

	if (layers > LAYER_LIMIT) {
		GPU_Debug_Log("Ordered compare: not run, translucent draws and shadows stack %d layers deep", layers);
		return;
	}

	TerrainPassType const pass = {
		width, height,
		color.data(), depth.data(), alpha.data(),
		atlas.data(), CANVAS_WIDTH, atlasheight,
		_ColorTables.data(), (int)(_ColorTables.size() / 256),
		_LightTables.data(), (int)(_LightTables.size() / 256),
		quads.data(), quads.size(),
		_Mask,
		_QuarterMask,
	};

	std::vector<std::uint16_t> gpucolor(area);
	std::vector<std::uint16_t> gpudepth(area);
	if (!Sprite_Renderer_Run_Terrain_Pass(pass, gpucolor.data(), gpudepth.data())) {
		GPU_Debug_Log("Ordered compare: the GPU pass could not run on this renderer");
		return;
	}

	int badcolor = 0;
	int baddepth = 0;
	int compared = 0;
	int excluded = 0;
	int first = -1;
	for (std::size_t i = 0; i < area; i++) {
		if (!seen[i]) {
			continue;
		}
		if (foreign[i]) {
			excluded++;
			continue;
		}
		compared++;
		bool const wrongcolor = gpucolor[i] != wantcolor[i];
		bool const wrongdepth = gpudepth[i] != wantdepth[i];
		badcolor += wrongcolor;
		baddepth += wrongdepth;
		if (first < 0 && (wrongcolor || wrongdepth)) {
			first = (int)i;
		}
	}

	GPU_Debug_Log("Ordered compare: %d draws in %d layers, %d color and %d depth mismatches of %d pixels, %d left out",
				  (int)quads.size(), layers, badcolor, baddepth, compared, excluded);
	if (first >= 0) {
		GPU_Debug_Log("  first at (%d, %d): color %04X GPU %04X before %04X, depth %04X GPU %04X before %04X",
					  first % width, first / width, wantcolor[first], gpucolor[first], color[first],
					  wantdepth[first], gpudepth[first], depth[first]);
	}
}


// Queues one pixel as a draw of its own. The offered color is what the GPU writes if its
// depth test passes; a pixel that is never covered is not drawn at all.
static void Add_Pixel(int x, int y, int zdepth, int stored, int alpha, bool covered, bool writedepth,
					  std::uint16_t offered, std::uint16_t before, std::uint16_t after, std::uint16_t depthafter, bool line)
{
	// A negative depth passes against anything but zero, which the GPU cannot say.
	if (alpha > 255 || (zdepth < 0 && stored == 0)) {
		_Skipped[alpha > 255 ? SKIP_ALPHA : SKIP_DEPTH]++;
		return;
	}

	auto solid = _SolidRows.find(offered);
	if (solid == _SolidRows.end()) {
		solid = _SolidRows.emplace(offered, (int)(_ColorTables.size() / 256)).first;
		_ColorTables.resize(_ColorTables.size() + 256, 0);
		_ColorTables[_ColorTables.size() - 255] = (std::uint16_t)offered;
	}
	auto flat = _LightRows.find(std::make_pair(-1, -1));
	if (flat == _LightRows.end()) {
		flat = _LightRows.emplace(std::make_pair(-1, -1), (int)(_LightTables.size() / 256)).first;
		_LightTables.resize(_LightTables.size() + 256, 0);
	}

	DrawType draw = {};
	draw.Source = SHAPE_SOURCE_PARTICLE;
	draw.Pixel = true;
	draw.Line = line;
	_LaserPixels += _InLaser;
	draw.Depth = true;
	draw.KeepDepth = !writedepth;
	draw.ColorRow = solid->second;
	draw.LightRow = flat->second;
	draw.Width = 1;
	draw.Height = 1;
	draw.First = _ColorBefore.size();
	draw.ScreenX = x;
	draw.ScreenY = y;
	if (!Place(draw)) {
		_Skipped[SKIP_OTHER]++;
		return;
	}

	int const z = std::max(zdepth, 0);
	_Texels.push_back(1);
	_Texels.push_back((std::uint8_t)z);
	_Texels.push_back(z > 65535 || !covered ? 0 : 255);
	_Texels.push_back((std::uint8_t)(z >> 8));
	_ColorBefore.push_back(before);
	_ColorAfter.push_back(after);
	_DepthBefore.push_back((std::uint16_t)stored);
	_DepthAfter.push_back(depthafter);
	_Alpha.push_back((std::uint8_t)alpha);
	_HiddenPixels += after == before;
	_Draws.push_back(draw);
}


void Static_Compare_Pixel(Surface & surface, int x, int y, int zdepth, int stored, int alpha, int color)
{
	if (!_Armed || !_Effects || surface.Bytes_Per_Pixel() != 2) {
		return;
	}
	unsigned short const * pixel = (unsigned short const *)surface.Lock(Point2D(x, y));
	if (pixel == NULL) {
		_Skipped[SKIP_OTHER]++;
		return;
	}
	std::uint16_t const before = *pixel;
	surface.Unlock();

	// A hidden pixel is offered in a color unlike the one there, so drawing it would show.
	bool const hidden = color < 0;
	Add_Pixel(x, y, zdepth, stored, alpha, true, false, (std::uint16_t)(hidden ? ~before : color),
			  before, hidden ? before : (std::uint16_t)color, (std::uint16_t)stored, false);
}


StaticLinePixelClass::StaticLinePixelClass(Surface & surface, unsigned short const * pixel, unsigned short const * depthpixel,
										   int depth, int alpha, bool writedepth) :
	Pixel(NULL),
	DepthPixel(depthpixel),
	X(0),
	Y(0),
	Depth(depth),
	Alpha(alpha),
	WriteDepth(writedepth),
	ColorBefore(0),
	DepthBefore(0)
{
	if (!_Armed || !_Effects || surface.Bytes_Per_Pixel() != 2) {
		return;
	}
	unsigned char const * base = (unsigned char const *)surface.Lock();
	if (base == NULL) {
		return;
	}
	std::ptrdiff_t const offset = (unsigned char const *)pixel - base;
	int const stride = surface.Stride();
	surface.Unlock();

	Pixel = pixel;
	X = (int)(offset % stride) / 2;
	Y = (int)(offset / stride);
	ColorBefore = *pixel;
	DepthBefore = *depthpixel;
}


StaticLinePixelClass::~StaticLinePixelClass(void)
{
	if (Pixel == NULL) {
		return;
	}
	// A pixel left alone is offered in a color unlike its own, so drawing it would show.
	std::uint16_t const after = *Pixel;
	bool const passed = after != ColorBefore || Depth < DepthBefore;
	std::uint16_t const offered = passed ? after : (std::uint16_t)~ColorBefore;

	// The alpha buffer gates the line: where it is zero, nothing is drawn.
	Add_Pixel(X, Y, Depth, DepthBefore, Alpha, Alpha != 0, WriteDepth,
			  offered, ColorBefore, after, *DepthPixel, true);
}


StaticLaserScopeClass::StaticLaserScopeClass(void)
{
	_InLaser = true;
	_Lasers++;
}


StaticLaserScopeClass::~StaticLaserScopeClass(void)
{
	_InLaser = false;
}


void Static_Compare_Blend_Format(int const shifts[6])
{
	std::copy_n(shifts, 6, _BlendShifts);
}


void Static_Compare_Blend(unsigned short const * pixel, int underred, int undergreen, int underblue,
						  int red, int green, int blue, int weight, int underweight, int cov,
						  bool blendred, bool blendgreen, bool blendblue)
{
	if (!_Armed || !_Effects) {
		return;
	}
	_Blends.push_back({
		{underred, undergreen, underblue}, {red, green, blue}, weight, underweight, cov,
		(blendred ? 1 : 0) | (blendgreen ? 2 : 0) | (blendblue ? 4 : 0),
	});
	_BlendWant.push_back(*pixel);
	_LaserPixels += _InLaser;
}


static void Compare_Blends(void)
{
	if (_Blends.empty()) {
		return;
	}
	std::vector<std::uint16_t> got(_Blends.size());
	if (!Sprite_Renderer_Run_Blend_Pass(_Blends.data(), _Blends.size(), _BlendShifts, got.data())) {
		GPU_Debug_Log("Blend compare: the GPU pass could not run on this renderer");
		return;
	}

	int bad = 0;
	std::size_t first = 0;
	for (std::size_t i = 0; i < got.size(); i++) {
		if (got[i] != _BlendWant[i]) {
			if (bad++ == 0) {
				first = i;
			}
		}
	}
	GPU_Debug_Log("Blend compare: %d antialiased line pixels, %d color mismatches", (int)got.size(), bad);
	if (bad != 0) {
		BlendPixelType const & pixel = _Blends[first];
		GPU_Debug_Log("  first: color %04X GPU %04X, weights %d %d, cov %d, blend %d",
					  _BlendWant[first], got[first], pixel.Weight, pixel.UnderWeight, pixel.Cov, pixel.Channels);
	}
}


void Static_Compare_End_Frame(void)
{
	if (!_Armed) {
		return;
	}
	if (_Waiting) {
		// Only a laser ends the wait. Sparks, markers and radius circles use the same code.
		bool const found = _LaserPixels != 0;
		if (!found) {
			Reset_Frame();		// Stay armed for the next frame.
			return;
		}
		_Waiting = false;
	}
	_Armed = false;

	if (_Lasers != 0) {
		GPU_Debug_Log("Static compare: %d lasers drawn, %d captured pixels from them", _Lasers, _LaserPixels);
	}
	Compare_Blends();
	if (_NarrowDraws != 0) {
		GPU_Debug_Log("Static compare: %d draws into 8 bit unit buffers left for the voxel stage", _NarrowDraws);
	}

	if (_Draws.empty()) {
		GPU_Debug_Log("Static compare: nothing captured, %d draws not supported", _Unsupported);
		GPU_Debug_Log("  geometry: %d draws differ from the software", _Misplaced);
		if (_Misplaced != 0 && _FirstMisplaced[0] != 0) {
			GPU_Debug_Log("%s", _FirstMisplaced);
		}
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
		quad.KeepDepth = draw.KeepDepth;
		quad.Darken = draw.Darken;
		quad.Blend = draw.Blend;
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
		_QuarterMask,
	};

	std::vector<std::uint16_t> gpucolor(area);
	std::vector<std::uint16_t> gpudepth(area);
	if (!Sprite_Renderer_Run_Terrain_Pass(pass, gpucolor.data(), gpudepth.data())) {
		GPU_Debug_Log("Static compare: the GPU pass could not run on this renderer");
		return;
	}

	int counts[SHAPE_SOURCE_COUNT] = {};
	int shadows = 0;
	int dots = 0;
	int lines = 0;
	int badcolor = 0;
	int baddepth = 0;
	std::size_t pixels = 0;
	bool described = false;
	char first[160] = "";

	for (DrawType const & draw : _Draws) {
		if (draw.Pixel) {
			(draw.Line ? lines : dots)++;
		} else {
			counts[draw.Source]++;
		}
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

	GPU_Debug_Log("Static compare: %d building, %d terrain object, %d overlay, %d overlay shadow draws (%d darkening)",
				  counts[SHAPE_SOURCE_BUILDING],
				  counts[SHAPE_SOURCE_TERRAIN_OBJECT], counts[SHAPE_SOURCE_OVERLAY], counts[SHAPE_SOURCE_OVERLAY_SHADOW], shadows);
	GPU_Debug_Log("  animated: %d animation, %d infantry, %d unit, %d particle, %d bullet draws",
				  counts[SHAPE_SOURCE_ANIM], counts[SHAPE_SOURCE_INFANTRY], counts[SHAPE_SOURCE_UNIT],
				  counts[SHAPE_SOURCE_PARTICLE], counts[SHAPE_SOURCE_BULLET]);
	GPU_Debug_Log("  effects: %d particle pixels, %d shaded line pixels, %d of them left unchanged", dots, lines, _HiddenPixels);
	GPU_Debug_Log("  %d color and %d depth mismatches of %d pixels, %d draws not supported",
				  badcolor, baddepth, (int)pixels, _Unsupported);
		GPU_Debug_Log("  geometry: %d draws differ from the software", _Misplaced);
		if (_Misplaced != 0 && _FirstMisplaced[0] != 0) {
			GPU_Debug_Log("%s", _FirstMisplaced);
		}
	GPU_Debug_Log("  skipped: %d reached no rows, %d alpha over 255, %d negative depth, %d other",
				  _Skipped[SKIP_NO_ROWS], _Skipped[SKIP_ALPHA], _Skipped[SKIP_DEPTH], _Skipped[SKIP_OTHER]);
	if (described) {
		GPU_Debug_Log("%s", first);
	}

	Compare_In_Order(atlas, height);
}
