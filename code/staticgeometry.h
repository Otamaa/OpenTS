/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <vector>


// What one shape draw was asked to do. X and Y are relative to the window.
struct StaticGeometryInputType
{
	int WindowX;
	int WindowY;
	int WindowWidth;
	int WindowHeight;
	int X;
	int Y;
	int Width;
	int Height;
	int ZDepth;				// The height offset added to the depth.
	int ScrollOffset;		// The depth buffer's.
	int BoundsY;			// The depth buffer's.
	bool RLE;
	bool DepthShape;

	// The depth gradient.
	int LineIncrement;
	int StepDenominator;
	int StepNumerator;
	int WrapIncrement;
	bool TopDown;
};


struct StaticGeometryType
{
	int X;					// Top left of what survives clipping, on the surface.
	int Y;
	int Width;
	int Height;
	int Left;				// Columns and rows of the shape that were clipped away.
	int Top;
	std::vector<int> RowDepth;
};


// Clips the draw and steps its depth as RLE_Blit and Bit_Blit do. False if nothing is left.
bool Static_Geometry(StaticGeometryInputType const & input, StaticGeometryType & out);
