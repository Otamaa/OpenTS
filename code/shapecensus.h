/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once


// Which static object is drawing.
enum ShapeSourceType
{
	SHAPE_SOURCE_NONE,
	SHAPE_SOURCE_TERRAIN_OBJECT,
	SHAPE_SOURCE_OVERLAY,
	SHAPE_SOURCE_OVERLAY_SHADOW,
	SHAPE_SOURCE_SMUDGE,
	SHAPE_SOURCE_BUILDING,
};


// Names the source of the shape draws made while it is in scope.
class ShapeSourceScopeClass
{
	public:
		explicit ShapeSourceScopeClass(ShapeSourceType source);
		~ShapeSourceScopeClass(void);

		ShapeSourceScopeClass(ShapeSourceScopeClass const &) = delete;
		ShapeSourceScopeClass & operator = (ShapeSourceScopeClass const &) = delete;

	private:
		ShapeSourceType Previous;
};


ShapeSourceType Shape_Source_Current(void);

// True inside a source scope while the GPU report is on.
bool Shape_Census_Active(void);

// Reports each distinct way of drawing once. The blitter name must outlive the session.
void Shape_Census_Record(char const * blitter, bool rle, unsigned flags, int zgrad, bool remap, bool zshape, bool tinted);
