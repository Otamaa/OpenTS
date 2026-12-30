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


// Debug comparison of the tree and overlay draws. Each draw's pixels are copied before and
// after the software blitter runs, and the GPU then repeats every draw on its own, so this
// checks the pixel rules, not placement, row depths or the order of draws.

void Static_Compare_Enable(bool enabled);

// Captures the draws of the next rendered frame.
void Static_Compare_Arm(void);
bool Static_Compare_Armed(void);

// Around one shape blit. Rows are only captured for a supported rule.
void Static_Compare_Begin_Draw(ShapeSourceType source, bool supported, bool darken, bool depth,
							   unsigned short const * colors, int levels, int brightness, unsigned short mask);
void Static_Compare_End_Draw(void);
bool Static_Compare_Capturing(void);

// Around the blitter's work on one row. The source is the row's pixel data, of which the
// first skip pixels are clipped away. The buffer pointers may be null.
void Static_Compare_Row_Before(void const * source, bool rle, int skip, int width, int rowdepth, short const * depthshape,
							   unsigned short const * dest, unsigned short * depthrow, unsigned short * alpharow);
void Static_Compare_Row_After(unsigned short const * dest, unsigned short * depthrow);

// Runs the comparison on whatever the frame captured, and reports it.
void Static_Compare_End_Frame(void);
