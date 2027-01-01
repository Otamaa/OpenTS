/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A debug survey of the blitters the static objects use, to decide which ones the GPU
// path has to reproduce.

#include "always.h"

#include "shapecensus.h"

#include "gpudebuglog.h"

#include <set>
#include <tuple>


static ShapeSourceType _Source = SHAPE_SOURCE_NONE;
static std::set<std::tuple<ShapeSourceType, char const *, bool, unsigned, int, bool, bool, bool>> _Seen;


ShapeSourceScopeClass::ShapeSourceScopeClass(ShapeSourceType source) :
	Previous(_Source)
{
	_Source = source;
}


ShapeSourceScopeClass::~ShapeSourceScopeClass(void)
{
	_Source = Previous;
}


ShapeSourceType Shape_Source_Current(void)
{
	return(_Source);
}


bool Shape_Census_Active(void)
{
	return(_Source != SHAPE_SOURCE_NONE && GPU_Debug_Log_Enabled());
}


void Shape_Census_Record(char const * blitter, bool rle, unsigned flags, int zgrad, bool remap, bool zshape, bool tinted)
{
	if (!Shape_Census_Active()) {
		return;
	}
	if (!_Seen.emplace(_Source, blitter, rle, flags, zgrad, remap, zshape, tinted).second) {
		return;
	}

	static char const * const names[] = { "none", "terrain object", "overlay", "overlay shadow", "smudge", "building",
										"animation", "infantry", "unit", "particle", "bullet" };
	GPU_Debug_Log("Shape census: %s | %s | %s | flags %04X zgrad %d%s%s%s",
				  names[_Source], blitter, rle ? "RLE" : "plain", flags, zgrad,
				  remap ? " remap" : "", zshape ? " zshape" : "", tinted ? " tinted" : "");
}
