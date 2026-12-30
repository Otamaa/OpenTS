/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "staticgeometry.h"

#include <algorithm>


bool Static_Geometry(StaticGeometryInputType const & input, StaticGeometryType & out)
{
	out.Left = std::max(0, -input.X);
	out.Top = std::max(0, -input.Y);
	int const x = std::max(0, input.X);
	int const y = std::max(0, input.Y);
	out.Width = std::min(input.X + input.Width, input.WindowWidth) - x;
	out.Height = std::min(input.Y + input.Height, input.WindowHeight) - y;
	out.RowDepth.clear();
	if (out.Width <= 0 || out.Height <= 0) {
		return(false);
	}
	out.X = input.WindowX + x;
	out.Y = input.WindowY + y;

	// A depth shape replaces the stepping, but only the RLE path reads one.
	bool const shaped = input.RLE && input.DepthShape;
	int fraction = 0;
	int depth;

	if (input.TopDown) {
		depth = (unsigned short)(input.ScrollOffset - (input.WindowY + y - input.BoundsY));
		depth += input.ZDepth;
		depth = (depth / input.LineIncrement) * input.LineIncrement;
	} else {
		// The two paths measure an upright sprite from different bottoms: RLE uses the
		// unclipped one, the plain path the clipped one.
		int const bottom = input.RLE ? input.Y + input.Height : y + out.Height;
		depth = (unsigned short)(input.ScrollOffset - (input.WindowY + bottom - 1 - input.BoundsY));
		depth += input.ZDepth;
		if (!shaped) {
			int const ratio = input.StepNumerator / input.StepDenominator;
			int const rise = bottom - y;
			depth = (depth / ratio) * ratio;
			depth -= rise / ratio;
			fraction = input.StepNumerator - rise % ratio;
			if (fraction == input.StepNumerator) {
				fraction = 0;
				depth += input.WrapIncrement;
			}
		}
	}

	for (int row = 0; row < out.Height; row++) {
		out.RowDepth.push_back(depth);
		if (!shaped) {
			fraction += input.StepDenominator;
			if (fraction >= input.StepNumerator) {
				depth += input.WrapIncrement;
				fraction -= input.StepNumerator;
			}
		}
	}
	return(true);
}
