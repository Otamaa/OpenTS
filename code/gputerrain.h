/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "terrainbatch.h"
#include "worldlayer.h"

#include <bgfx/bgfx.h>


// Draws a terrain batch with its own depth test. Only the renderer includes this header.
class GpuTerrainClass
{
	public:
		void Init(bgfx::RendererType::Enum renderer);
		void Shutdown(void);

		// Keeps a copy of the batch's textures and vertices for later draws.
		void Upload(TerrainBatchClass const & batch);

		// Draws into the window rectangle (x, y, width, height), which shows the frame
		// rectangle region.
		void Draw(bgfx::ViewId view, LayerRectClass const & region, float x, float y, float width, float height);

	private:
		bgfx::ProgramHandle Program = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle AtlasSampler = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle PaletteSampler = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle AtlasTexture = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle PaletteTexture = BGFX_INVALID_HANDLE;
		std::uint32_t AtlasVersion = 0;
		std::vector<TerrainBatchClass::VertexClass> Vertices;
};
