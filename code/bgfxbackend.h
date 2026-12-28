/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "nativewindow.hh"
#include "scalefilter.h"
#include "terrainbatch.h"
#include "worldlayer.h"

#include <cstdint>


enum BackendRenderer {
	BACKEND_RENDERER_AUTO,
	BACKEND_RENDERER_D3D11,
	BACKEND_RENDERER_D3D12,
	BACKEND_RENDERER_VULKAN,
	BACKEND_RENDERER_OPENGL,
};


enum BackendScaleMode {
	BACKEND_SCALE_NEAREST,
	BACKEND_SCALE_LINEAR,
	BACKEND_SCALE_PIXELART,
};


// Drawable sizes are physical pixel dimensions supplied by the application shell.
bool Backend_Init(NativeWindow const & window, int drawablewidth, int drawableheight, BackendRenderer renderer, bool vsync);
void Backend_Shutdown(void);

bool Backend_Set_Frame_Size(int width, int height);
void Backend_On_Resize(int drawablewidth, int drawableheight);

// The filter and sharpening the next presents use. Sharpness is 0 to 100.
void Backend_Set_Scale_Filter(ScaleFilter::Type filter, int sharpness);

// With layering on, the filters touch only the battlefield rectangle given with the
// interface layer, and nothing until one is given. The layer holds one value per frame
// pixel, as WorldLayerClass::Build makes it. With layering off they take the whole frame.
void Backend_Set_Layering(bool enabled);
void Backend_Set_World_Layer(std::uint32_t const * layer, LayerRectClass const & world);

// The GPU terrain preview. Set keeps a copy of the batch and the frame rectangle it is
// to cover; Draw paints it over the presented frame, given where that frame went. A
// batch that has not been set again for a second is dropped.
void Backend_Set_Terrain(TerrainBatchClass const & batch, LayerRectClass const & region);
void Backend_Draw_Terrain(int destx, int desty, int destwidth, int destheight);

bool Backend_Present(void const * pixels, int pitch, int destx, int desty, int destwidth, int destheight, BackendScaleMode mode);
void Backend_End_Frame(void);

void Backend_Build_Ortho_Projection(float * result, int width, int height);

bool Backend_Frame_Is_Point_Sampled(void);

char const * Backend_Renderer_Name(void);
bool Backend_Renderer_Is_Null(void);
