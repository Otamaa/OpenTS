/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "gputerrain.h"

#include <bx/math.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "glsl/vs_terrain.sc.bin.h"
#include "glsl/fs_terrain.sc.bin.h"
#include "spirv/vs_terrain.sc.bin.h"
#include "spirv/fs_terrain.sc.bin.h"
#if defined(_WIN32)
#include "dxbc/vs_terrain.sc.bin.h"
#include "dxbc/fs_terrain.sc.bin.h"
#endif


static bgfx::VertexLayout _Layout;


static bgfx::ShaderHandle Create_Shader(std::uint8_t const * data, std::size_t size)
{
	return(bgfx::createShader(bgfx::makeRef(data, static_cast<std::uint32_t>(size))));
}


#define CREATE_PROGRAM(suffix) bgfx::createProgram( \
	Create_Shader(vs_terrain_##suffix, sizeof(vs_terrain_##suffix)), \
	Create_Shader(fs_terrain_##suffix, sizeof(fs_terrain_##suffix)), true)


void GpuTerrainClass::Init(bgfx::RendererType::Enum renderer)
{
	switch (renderer) {
#if defined(_WIN32)
		case bgfx::RendererType::Direct3D11:
			Program = CREATE_PROGRAM(dxbc);
			break;
#endif
		case bgfx::RendererType::Vulkan:
			Program = CREATE_PROGRAM(spv);
			break;

		case bgfx::RendererType::OpenGL:
			Program = CREATE_PROGRAM(glsl);
			break;

		default:
			break;
	}

	_Layout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 2, bgfx::AttribType::Float)
		.end();
	AtlasSampler = bgfx::createUniform("s_atlas", bgfx::UniformType::Sampler);
	PaletteSampler = bgfx::createUniform("s_palette", bgfx::UniformType::Sampler);
}


void GpuTerrainClass::Shutdown(void)
{
	if (bgfx::isValid(Program)) {
		bgfx::destroy(Program);
		Program = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(AtlasSampler)) {
		bgfx::destroy(AtlasSampler);
		AtlasSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(PaletteSampler)) {
		bgfx::destroy(PaletteSampler);
		PaletteSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(AtlasTexture)) {
		bgfx::destroy(AtlasTexture);
		AtlasTexture = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(PaletteTexture)) {
		bgfx::destroy(PaletteTexture);
		PaletteTexture = BGFX_INVALID_HANDLE;
	}
	AtlasVersion = 0;
	Vertices.clear();
}


void GpuTerrainClass::Upload(TerrainBatchClass const & batch)
{
	Vertices = batch.Vertices();
	if (Vertices.empty()) {
		return;
	}

	constexpr std::uint16_t atlas = TerrainBatchClass::ATLAS_SIZE;
	constexpr std::uint16_t rows = TerrainBatchClass::PALETTE_ROWS;

	if (!bgfx::isValid(AtlasTexture)) {
		AtlasTexture = bgfx::createTexture2D(atlas, atlas, false, 1, bgfx::TextureFormat::RGBA8);
		AtlasVersion = 0;
	}
	if (!bgfx::isValid(PaletteTexture)) {
		PaletteTexture = bgfx::createTexture2D(256, rows, false, 1, bgfx::TextureFormat::BGRA8);
	}

	if (AtlasVersion != batch.Atlas_Version()) {
		bgfx::updateTexture2D(AtlasTexture, 0, 0, 0, 0, atlas, atlas,
			bgfx::copy(batch.Atlas().data(), static_cast<std::uint32_t>(batch.Atlas().size() * 4)));
		AtlasVersion = batch.Atlas_Version();
	}

	std::uint16_t const used = static_cast<std::uint16_t>(batch.Palette().size() / 256);
	bgfx::updateTexture2D(PaletteTexture, 0, 0, 0, 0, 256, used,
		bgfx::copy(batch.Palette().data(), static_cast<std::uint32_t>(batch.Palette().size() * 4)));
}


void GpuTerrainClass::Draw(bgfx::ViewId view, LayerRectClass const & region, float x, float y, float width, float height)
{
	if (!bgfx::isValid(Program) || !bgfx::isValid(AtlasTexture) || Vertices.empty() || region.Width <= 0 || region.Height <= 0) {
		return;
	}

	std::uint32_t const count = static_cast<std::uint32_t>(Vertices.size());
	if (bgfx::getAvailTransientVertexBuffer(count, _Layout) < count) {
		return;
	}

	bgfx::TransientVertexBuffer buffer;
	bgfx::allocTransientVertexBuffer(&buffer, count, _Layout);
	std::memcpy(buffer.data, Vertices.data(), count * sizeof(TerrainBatchClass::VertexClass));

	float projection[16];
	bx::mtxOrtho(projection, static_cast<float>(region.X), static_cast<float>(region.X + region.Width),
		static_cast<float>(region.Y + region.Height), static_cast<float>(region.Y), 0.0f, 1.0f, 0.0f,
		bgfx::getCaps()->homogeneousDepth);

	bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
	bgfx::setViewRect(view, static_cast<std::uint16_t>(x), static_cast<std::uint16_t>(y),
		static_cast<std::uint16_t>(width), static_cast<std::uint16_t>(height));
	bgfx::setViewClear(view, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x000000FF, 1.0f, 0);
	bgfx::setViewTransform(view, nullptr, projection);

	std::uint32_t const point = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT;
	bgfx::setTexture(0, AtlasSampler, AtlasTexture, point);
	bgfx::setTexture(1, PaletteSampler, PaletteTexture, point);
	bgfx::setVertexBuffer(0, &buffer);
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL);
	bgfx::submit(view, Program);
}
