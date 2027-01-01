/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "shapecensus.h"


class DepthShapeClass;
class Surface;


// Debug comparison of the tree and overlay draws. The GPU path works out each draw's
// clipping, row depths and pixels from the request alone, and they are checked against
// what the software blitter did. Draws are compared one at a time, then replayed together
// in order and compared as one picture.

// One shape draw as Draw_Shape hands it to the blitter. X and Y are relative to the window.
struct StaticDrawRequestType
{
	Surface * Target;
	void const * Data;
	bool RLE;
	int WindowX;
	int WindowY;
	int WindowWidth;
	int WindowHeight;
	int X;
	int Y;
	int Width;
	int Height;
	int ZDepth;
	int ZGrad;
	DepthShapeClass * DepthShape;
	int DepthShapeX;
	int DepthShapeY;
};

// Static objects and animated sprites are switched separately.
void Static_Compare_Enable(bool statics, bool animated, bool effects);

// Captures the draws of the next rendered frame.
void Static_Compare_Arm(void);
bool Static_Compare_Armed(void);

// Captures every frame until one has pixels drawn by a laser, and compares that one.
void Static_Compare_Wait_For_Particles(void);

// The blitter's pixel rule.
struct StaticRuleType
{
	bool Darken;
	bool Depth;						// Test depth, and write it unless KeepDepth.
	bool KeepDepth;
	unsigned char const * Remap;	// The house color table, or null.
	int Blend;						// 25, 50 or 75 percent translucency, else 0.
	unsigned short QuarterMask;
};

// Around one shape blit. Rows are only captured for a supported rule.
void Static_Compare_Begin_Draw(ShapeSourceType source, bool supported, StaticRuleType const & rule, StaticDrawRequestType const & request,
							   unsigned short const * colors, int levels, int brightness, unsigned short mask);
void Static_Compare_End_Draw(void);

// A particle pixel, called before it is written. The color is what the software is about to
// write, or negative where the depth test hid the pixel. Alpha is the alpha buffer's value.
void Static_Compare_Pixel(Surface & surface, int x, int y, int zdepth, int stored, int alpha, int color);
bool Static_Compare_Capturing(void);

// Around the blitter's work on one row. The source is the row's pixel data, of which the
// first skip pixels are clipped away. The buffer pointers may be null.
void Static_Compare_Row_Before(void const * source, bool rle, int skip, int width, int rowdepth, short const * depthshape,
							   unsigned short const * dest, unsigned short * depthrow, unsigned short * alpharow);
void Static_Compare_Row_After(unsigned short const * dest, unsigned short * depthrow);

// Watches one pixel of a line: construct before the line touches it, and it is compared
// with what is there when this goes out of scope.
class StaticLinePixelClass
{
	public:
		StaticLinePixelClass(Surface & surface, unsigned short const * pixel, unsigned short const * depthpixel,
							 int depth, int alpha, bool writedepth);
		~StaticLinePixelClass(void);

		StaticLinePixelClass(StaticLinePixelClass const &) = delete;
		StaticLinePixelClass & operator = (StaticLinePixelClass const &) = delete;

	private:
		unsigned short const * Pixel;		// Null when not capturing.
		unsigned short const * DepthPixel;
		int X;
		int Y;
		int Depth;
		int Alpha;
		bool WriteDepth;
		unsigned short ColorBefore;
		unsigned short DepthBefore;
};

// For antialiased lines. The format is the surface's RedLeft, RedRight, GreenLeft,
// GreenRight, BlueLeft and BlueRight. Blend is called after a pixel is written, with the inputs it was made
// from, and the GPU repeats the arithmetic. Depth and position are not checked.
void Static_Compare_Blend_Format(int const shifts[6]);
void Static_Compare_Blend(unsigned short const * pixel, int underred, int undergreen, int underblue,
						  int red, int green, int blue, int weight, int underweight, int cov,
						  bool blendred, bool blendgreen, bool blendblue);

// Marks the pixels drawn while in scope as a laser's, since other lines use the same code.
class StaticLaserScopeClass
{
	public:
		StaticLaserScopeClass(void);
		~StaticLaserScopeClass(void);

		StaticLaserScopeClass(StaticLaserScopeClass const &) = delete;
		StaticLaserScopeClass & operator = (StaticLaserScopeClass const &) = delete;
};

// Runs the comparison on whatever the frame captured, and reports it.
void Static_Compare_End_Frame(void);
