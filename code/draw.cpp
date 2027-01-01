/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                     $Archive:: /Commando/Library/Draw.cpp                                  $*
 *                                                                                             *
 *                      $Author:: Greg_h                                                      $*
 *                                                                                             *
 *                     $Modtime:: 7/22/97 11:37a                                              $*
 *                                                                                             *
 *                    $Revision:: 1                                                           $*
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "draw.h"

#include "blit.h"
#include "bsurface.h"
#include "convert.h"
#include "shapecensus.h"
#include "shapeset.h"
#include "staticcompare.h"
#include "tilerecorder.h"

#include "zgrad.hh"

#include <typeinfo>


// Records a smudge for the comparison if it used a blitter the GPU path reproduces.
static void Record_Smudge(ConvertClass const & convert, bool supported, bool plain, void const * data, Rect const & area, Rect const & clip, int intensity)
{
	if (!supported) {
		Tile_Recorder_Note_Other_Draw();
		return;
	}

	TileDrawRecordType record = {};
	record.Image = data;
	record.Translate = convert.Alpha_Color_Table();
	record.IntensityLevels = convert.Alpha_Levels();
	record.Brightness = intensity;
	record.X = area.X;
	record.Y = area.Y;
	record.ClipX = clip.X;
	record.ClipY = clip.Y;
	record.ClipWidth = clip.Width;
	record.ClipHeight = clip.Height;
	record.ShapeWidth = area.Width;
	record.ShapeHeight = area.Height;
	record.ShapePlain = plain;
	Tile_Recorder_Add(record);
}


/***********************************************************************************************
 * Draw_Shape -- Draw a shape to the surface.                                                  *
 *                                                                                             *
 *    This is the largely general purpose shape drawing routine for the game. All non-voxel    *
 *    shape drawing will pass through this routine.                                            *
 *                                                                                             *
 * INPUT:   surface  -- The destination surface for the draw.                                  *
 *                                                                                             *
 *          convert  -- The converter to use for the pixel transformation.                     *
 *                                                                                             *
 *          shapefile   -- Pointer to the shapefile data block. NULL draws nothing.            *
 *                                                                                             *
 *          shapenum -- The shape number within the shape file data block specified.           *
 *                                                                                             *
 *          point    -- The draw point for this shape on the destination surface. This point   *
 *                      is relative to the clipping window.                                    *
 *                                                                                             *
 *          window   -- The clipping window to use for this draw.                              *
 *                                                                                             *
 *          flags    -- Shape draw control flags. These flags are used to extract the          *
 *                      proper blitter from the converter object.                              *
 *                                                                                             *
 *          remap    -- Auxiliary remap table used for the draw process. House ownership can   *
 *                      be controlled with this parameter.                                     *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/27/1997 JLB : Created.                                                                 *
 *=============================================================================================*/
void Draw_Shape(Surface & surface, ConvertClass & convert, ShapeSet const * shapefile, int shapenum, Point2D const & point, Rect const & window, ShapeFlags_Type flags, unsigned char const * remap, int height_offset, ZGradientType zgrad, int intensity, DepthShapeClass * z_shape, Point2D z_off)
{
	assert((flags & SHAPE_PREDATOR) == 0);	// Not yet supported.
	assert(shapenum != -1);

	if (shapefile == NULL) {
		return;
	}

	convert.Set_Remap(remap);
	int x = point.X;
	int y = point.Y;
	Rect rect = shapefile->Get_Rect(shapenum);
	void const * buffer = shapefile->Get_Data(shapenum);
	int width = shapefile->Get_Width();
	int height = shapefile->Get_Height();
	BSurface const shape(rect.Width, rect.Height, 1, (void *)buffer);

	Point2D zpoint = z_off;

	/*
	**	Centered shapes must have their start position adjusted
	**	according to their width and height.
	*/
	if (flags & SHAPE_CENTER) {
		x -= width/2;
		y -= height/2;
	}

	if (z_shape != NULL) {
		zpoint -= ((Point2D(width, height) / 2) - Point2D(rect.X, rect.Y));
	}

	/*
	**	Factor the offset of the shape data (logical) into the draw
	**	position. Since the actual embedded shape pixels have no
	**	(transparent) offset, remove the offset coefficient.
	*/
	x += rect.X;
	y += rect.Y;
	rect.X = 0;
	rect.Y = 0;

	/*
	**	If the remap table supplied is not NULL, then set the remap flag so that
	**	the appropriate blitter will be selected.
	*/
	if (remap != NULL) {
		flags = ShapeFlags_Type(flags | SHAPE_REMAP);
	}

	/*
	**	Blit the pixels according to the flags specified and whether this is
	**	an RLE compressed shape. RLE compression uses different blitter routines
	**	than the normal method.
	*/
	if (shapefile->Is_RLE_Compressed(shapenum)) {
		RLEBlitter const * blitter = convert.RLEBlitter_From_Flags(flags);
		if (blitter != NULL) {
			if (Shape_Census_Active()) {
				Shape_Census_Record(typeid(*blitter).name(), true, (unsigned)flags, (int)zgrad, remap != NULL, z_shape != NULL, intensity != 1000);
			}
			// Smudges are drawn during the terrain pass, so the comparison needs them in order.
			if (Tile_Recorder_Is_Recording() && Shape_Source_Current() == SHAPE_SOURCE_SMUDGE) {
				Record_Smudge(convert, blitter == convert.Alpha_RLE_Blitter(), false, buffer,
							  Rect(window.X + x, window.Y + y, rect.Width, rect.Height), window, intensity);
			}
			ShapeSourceType const source = Shape_Source_Current();
			if (Static_Compare_Armed() && source != SHAPE_SOURCE_NONE && source != SHAPE_SOURCE_SMUDGE) {
				StaticRuleType rule = {};
				bool remaps = false;
				bool const supported = convert.Comparable_Rule(blitter, rule.Darken, rule.Depth, rule.KeepDepth, remaps, rule.Blend)
						&& (!remaps || convert.Remap_Table() != NULL);
				rule.Remap = remaps ? convert.Remap_Table() : NULL;
				rule.QuarterMask = convert.Quarter_Mask();
				StaticDrawRequestType const request = {
					&surface, buffer, true,
					window.X, window.Y, window.Width, window.Height,
					x, y, rect.Width, rect.Height,
					height_offset, (int)zgrad,
					z_shape, zpoint.X, zpoint.Y,
				};
				Static_Compare_Begin_Draw(source, supported, rule, request, convert.Alpha_Color_Table(),
										  convert.Alpha_Levels(), intensity, convert.Shade_Mask());
			}
			RLE_Blit(surface, window, Rect(x, y, rect.Width, rect.Height), shape, rect, rect, *blitter, height_offset, zgrad, intensity, 0, z_shape, zpoint);
			Static_Compare_End_Draw();
		}
	} else {
		Blitter const * blitter = convert.Blitter_From_Flags(flags);
		if (blitter != NULL) {
			if (Shape_Census_Active()) {
				Shape_Census_Record(typeid(*blitter).name(), false, (unsigned)flags, (int)zgrad, remap != NULL, z_shape != NULL, intensity != 1000);
			}
			if (Tile_Recorder_Is_Recording() && Shape_Source_Current() == SHAPE_SOURCE_SMUDGE) {
				Record_Smudge(convert, blitter == convert.Alpha_Blitter(), true, buffer,
							  Rect(window.X + x, window.Y + y, rect.Width, rect.Height), window, intensity);
			}
			ShapeSourceType const source = Shape_Source_Current();
			if (Static_Compare_Armed() && source != SHAPE_SOURCE_NONE && source != SHAPE_SOURCE_SMUDGE) {
				StaticRuleType rule = {};
				bool remaps = false;
				bool const supported = convert.Comparable_Rule(blitter, rule.Darken, rule.Depth, rule.KeepDepth, remaps, rule.Blend)
						&& (!remaps || convert.Remap_Table() != NULL);
				rule.Remap = remaps ? convert.Remap_Table() : NULL;
				rule.QuarterMask = convert.Quarter_Mask();
				StaticDrawRequestType const request = {
					&surface, buffer, false,
					window.X, window.Y, window.Width, window.Height,
					x, y, rect.Width, rect.Height,
					height_offset, (int)zgrad,
					z_shape, zpoint.X, zpoint.Y,
				};
				Static_Compare_Begin_Draw(source, supported, rule, request, convert.Alpha_Color_Table(),
										  convert.Alpha_Levels(), intensity, convert.Shade_Mask());
			}
			Bit_Blit(surface, window, Rect(x, y, rect.Width, rect.Height), shape, shape.Get_Rect(), rect, *blitter, height_offset, zgrad, intensity, 0);
			Static_Compare_End_Draw();
		}
	}
}


/***********************************************************************************************
 * Blit_Block -- Blit a block of data to the surface.                                          *
 *                                                                                             *
 *    This function serves as a wrapper to the normal Bit_Blit function. It is used to control *
 *    the blitter according to remap parameter specified.                                      *
 *                                                                                             *
 * INPUT:   surface  -- The destination surface of this blit.                                  *
 *                                                                                             *
 *          convert  -- The convert class for pixel transformation.                            *
 *                                                                                             *
 *          source   -- The source surface to blit from.                                       *
 *                                                                                             *
 *          sourcerect  -- The source rectangle within the source surface to blit from.        *
 *                                                                                             *
 *          point    -- The draw point of this blit (upper left corner).                       *
 *                                                                                             *
 *          window   -- The clipping window for this blit. The destination rectangle is        *
 *                      relative  to this clipping window.                                     *
 *                                                                                             *
 *          remap    -- The remapping table pointer (optional) to be used for ownership        *
 *                      remapping control.                                                     *
 *                                                                                             *
 *          blitter  -- Preexisting blitter to use. If this parameter is NULL, then a blitter  *
 *                      object is created from the convert object supplied.                    *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/27/1997 JLB : Created.                                                                 *
 *=============================================================================================*/
void Blit_Block(Surface & surface, ConvertClass & convert, Surface const & source, Rect const & sourcerect, Point2D const & point, Rect const & window, unsigned char const * remap, Blitter const * blitter, int height_offset, ZGradientType zgrad, int intensity, int unknown)
{
	convert.Set_Remap(remap);

	if (blitter == NULL) {
		blitter = convert.Blitter_From_Flags((remap != NULL) ? SHAPE_REMAP : SHAPE_NORMAL);
	}

	/*
	**	Submit the image to the destination surface.
	*/
	Bit_Blit(surface, window, Rect(point.X, point.Y, sourcerect.Width, sourcerect.Height), source, source.Get_Rect(), sourcerect, *blitter, height_offset, zgrad, intensity, unknown);
}
