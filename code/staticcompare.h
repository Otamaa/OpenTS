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
void Static_Compare_Enable(bool statics, bool animated);

// Captures the draws of the next rendered frame.
void Static_Compare_Arm(void);
bool Static_Compare_Armed(void);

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

// Counts a pixel an animated sprite wrote without a blitter, which is not compared.
void Static_Compare_Note_Direct_Pixel(void);
bool Static_Compare_Capturing(void);

// Around the blitter's work on one row. The source is the row's pixel data, of which the
// first skip pixels are clipped away. The buffer pointers may be null.
void Static_Compare_Row_Before(void const * source, bool rle, int skip, int width, int rowdepth, short const * depthshape,
							   unsigned short const * dest, unsigned short * depthrow, unsigned short * alpharow);
void Static_Compare_Row_After(unsigned short const * dest, unsigned short * depthrow);

// Runs the comparison on whatever the frame captured, and reports it.
void Static_Compare_End_Frame(void);
