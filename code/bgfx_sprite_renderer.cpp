/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "bgfx_sprite_renderer.hh"

#include "bgfxbackend.h"
#include "bgfxviews.hh"

#include <bgfx/bgfx.h>
#include <cstring>
#include <vector>

#include "glsl/vs_sprite.sc.bin.h"
#include "glsl/fs_sprite.sc.bin.h"
#include "glsl/vs_terrain.sc.bin.h"
#include "glsl/fs_terrain.sc.bin.h"
#include "glsl/fs_terrain_init.sc.bin.h"
#include "glsl/fs_terrain_blend.sc.bin.h"
#include "spirv/vs_sprite.sc.bin.h"
#include "spirv/fs_sprite.sc.bin.h"
#include "spirv/vs_terrain.sc.bin.h"
#include "spirv/fs_terrain.sc.bin.h"
#include "spirv/fs_terrain_init.sc.bin.h"
#include "spirv/fs_terrain_blend.sc.bin.h"
#if defined(_WIN32)
#include "dxbc/vs_sprite.sc.bin.h"
#include "dxbc/fs_sprite.sc.bin.h"
#include "dxbc/vs_terrain.sc.bin.h"
#include "dxbc/fs_terrain.sc.bin.h"
#include "dxbc/fs_terrain_init.sc.bin.h"
#include "dxbc/fs_terrain_blend.sc.bin.h"
#endif


struct SpriteVertex
{
	float X;
	float Y;
	float U;
	float V;
	std::uint32_t Color;	// Bytes in R, G, B, A order.
};

static_assert(sizeof(SpriteVertex) == 20);
static_assert(offsetof(SpriteVertex, U) == 8);
static_assert(offsetof(SpriteVertex, Color) == 16);


static bgfx::VertexLayout _Layout;
static bgfx::ProgramHandle _Program = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _Sampler = BGFX_INVALID_HANDLE;
static bgfx::TextureHandle _TestTexture = BGFX_INVALID_HANDLE;

static bgfx::VertexLayout _TerrainLayout;
static bgfx::ProgramHandle _TerrainProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _TerrainInitProgram = BGFX_INVALID_HANDLE;
static bgfx::ProgramHandle _BlendProgram = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _BlendDivide = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _BlendMultiply = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _TerrainSamplers[4];
static bgfx::UniformHandle _InitSamplers[2];
static bgfx::UniformHandle _UnderSampler = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _TerrainSize = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _TerrainRows = BGFX_INVALID_HANDLE;
static bgfx::UniformHandle _TerrainQuarter = BGFX_INVALID_HANDLE;

struct TerrainVertex
{
	float X;
	float Y;
	float U;
	float V;
	float ColorRow;
	float LightRow;
	float BaseDepth;
	float Darken;
};


struct ShaderBytesType
{
	std::uint8_t const * Data;
	std::uint32_t Size;
};


static bgfx::ProgramHandle Link(ShaderBytesType vs, ShaderBytesType fs)
{
	bgfx::ShaderHandle const vertex = bgfx::createShader(bgfx::makeRef(vs.Data, vs.Size));
	bgfx::ShaderHandle const fragment = bgfx::createShader(bgfx::makeRef(fs.Data, fs.Size));
	if (!bgfx::isValid(vertex) || !bgfx::isValid(fragment)) {
		if (bgfx::isValid(vertex)) {
			bgfx::destroy(vertex);
		}
		if (bgfx::isValid(fragment)) {
			bgfx::destroy(fragment);
		}
		return BGFX_INVALID_HANDLE;
	}
	return(bgfx::createProgram(vertex, fragment, true));
}


// Direct3D 12 has no shaders here, as with the scale filters.
static void Create_Programs(void)
{
#define BYTES(name) ShaderBytesType{name, sizeof(name)}
#define SPRITE_SET(suffix) \
	_Program = Link(BYTES(vs_sprite_##suffix), BYTES(fs_sprite_##suffix)); \
	_TerrainProgram = Link(BYTES(vs_terrain_##suffix), BYTES(fs_terrain_##suffix)); \
	_TerrainInitProgram = Link(BYTES(vs_terrain_##suffix), BYTES(fs_terrain_init_##suffix)); \
	_BlendProgram = Link(BYTES(vs_terrain_##suffix), BYTES(fs_terrain_blend_##suffix))

	switch (bgfx::getRendererType()) {
#if defined(_WIN32)
		case bgfx::RendererType::Direct3D11:
			SPRITE_SET(dxbc);
			break;
#endif
		case bgfx::RendererType::Vulkan:
			SPRITE_SET(spv);
			break;

		case bgfx::RendererType::OpenGL:
			SPRITE_SET(glsl);
			break;

		default:
			break;
	}
#undef SPRITE_SET
#undef BYTES
}


bool Sprite_Renderer_Init(void)
{
	for (bgfx::UniformHandle & sampler : _TerrainSamplers) {
		sampler = BGFX_INVALID_HANDLE;
	}
	for (bgfx::UniformHandle & sampler : _InitSamplers) {
		sampler = BGFX_INVALID_HANDLE;
	}

	_Layout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
		.end();

	_TerrainLayout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord1, 4, bgfx::AttribType::Float)
		.end();

	Create_Programs();

	char const * const terrain[4] = { "s_atlas", "s_lut", "s_light", "s_alpha" };
	_InitSamplers[0] = bgfx::createUniform("s_color", bgfx::UniformType::Sampler);
	_InitSamplers[1] = bgfx::createUniform("s_depth", bgfx::UniformType::Sampler);
	for (int i = 0; i < 4; i++) {
		_TerrainSamplers[i] = bgfx::createUniform(terrain[i], bgfx::UniformType::Sampler);
	}
	_TerrainQuarter = bgfx::createUniform("u_terrainQuarter", bgfx::UniformType::Vec4);
	_UnderSampler = bgfx::createUniform("s_under", bgfx::UniformType::Sampler);
	_BlendDivide = bgfx::createUniform("u_blendDivide", bgfx::UniformType::Vec4);
	_BlendMultiply = bgfx::createUniform("u_blendMultiply", bgfx::UniformType::Vec4);
	_TerrainSize = bgfx::createUniform("u_terrainSize", bgfx::UniformType::Vec4);
	_TerrainRows = bgfx::createUniform("u_terrainRows", bgfx::UniformType::Vec4);
	_Sampler = bgfx::createUniform("s_tex", bgfx::UniformType::Sampler);

	// Red, green / blue, half transparent white: shows orientation and blending.
	static std::uint8_t const texels[16] = {
		255, 0, 0, 255,		0, 255, 0, 255,
		0, 0, 255, 255,		255, 255, 255, 128,
	};
	_TestTexture = bgfx::createTexture2D(2, 2, false, 1, bgfx::TextureFormat::RGBA8, 0, bgfx::makeRef(texels, sizeof(texels)));

	if (!bgfx::isValid(_Program) || !bgfx::isValid(_Sampler) || !bgfx::isValid(_TestTexture)) {
		Sprite_Renderer_Shutdown();
		return(false);
	}
	return(true);
}


template <typename HandleType>
static void Release(HandleType & handle)
{
	if (bgfx::isValid(handle)) {
		bgfx::destroy(handle);
		handle = BGFX_INVALID_HANDLE;
	}
}


void Sprite_Renderer_Shutdown(void)
{
	Release(_TerrainProgram);
	Release(_TerrainInitProgram);
	for (bgfx::UniformHandle & sampler : _TerrainSamplers) {
		Release(sampler);
	}
	for (bgfx::UniformHandle & sampler : _InitSamplers) {
		Release(sampler);
	}
	Release(_UnderSampler);
	Release(_TerrainQuarter);
	Release(_BlendProgram);
	Release(_BlendDivide);
	Release(_BlendMultiply);
	Release(_TerrainSize);
	Release(_TerrainRows);

	if (bgfx::isValid(_TestTexture)) {
		bgfx::destroy(_TestTexture);
		_TestTexture = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_Sampler)) {
		bgfx::destroy(_Sampler);
		_Sampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(_Program)) {
		bgfx::destroy(_Program);
		_Program = BGFX_INVALID_HANDLE;
	}
}


void Sprite_Renderer_Draw_Test_Quad(int destx, int desty, int destwidth, int destheight, int framewidth, int frameheight)
{
	if (!bgfx::isValid(_Program) || bgfx::getAvailTransientVertexBuffer(6, _Layout) < 6) {
		return;
	}

	float projection[16];
	Backend_Build_Ortho_Projection(projection, framewidth, frameheight);
	bgfx::setViewFrameBuffer(VIEW_SPRITE, BGFX_INVALID_HANDLE);
	bgfx::setViewMode(VIEW_SPRITE, bgfx::ViewMode::Sequential);
	bgfx::setViewRect(VIEW_SPRITE, (std::int16_t)destx, (std::int16_t)desty, (std::uint16_t)destwidth, (std::uint16_t)destheight);
	bgfx::setViewTransform(VIEW_SPRITE, nullptr, projection);

	bgfx::TransientVertexBuffer buffer;
	bgfx::allocTransientVertexBuffer(&buffer, 6, _Layout);

	SpriteVertex * vertex = (SpriteVertex *)buffer.data;
	std::uint32_t const white = 0xFFFFFFFF;
	float const left = 8.0f;
	float const top = 8.0f;
	float const right = left + 64.0f;
	float const bottom = top + 64.0f;

	vertex[0] = { left, top, 0.0f, 0.0f, white };
	vertex[1] = { right, top, 1.0f, 0.0f, white };
	vertex[2] = { right, bottom, 1.0f, 1.0f, white };
	vertex[3] = { left, top, 0.0f, 0.0f, white };
	vertex[4] = { right, bottom, 1.0f, 1.0f, white };
	vertex[5] = { left, bottom, 0.0f, 1.0f, white };

	bgfx::setVertexBuffer(0, &buffer);
	bgfx::setTexture(0, _Sampler, _TestTexture, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
	bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_ALPHA);
	bgfx::submit(VIEW_SPRITE, _Program);
}


static void Add_Quad(std::vector<TerrainVertex> & vertices, TerrainQuadType const & quad)
{
	float const left = (float)quad.X;
	float const top = (float)quad.Y;
	float const right = left + (float)quad.Width;
	float const bottom = top + (float)quad.Height;
	float const u0 = (float)quad.AtlasX;
	float const v0 = (float)quad.AtlasY;
	float const u1 = u0 + (float)quad.Width;
	float const v1 = v0 + (float)quad.Height;
	float const color = (float)quad.ColorRow;
	float const light = (float)quad.LightRow;
	float const depth = (float)quad.BaseDepth;
	// 0 opaque, 1 darken, then 2, 3 and 4 for the translucencies.
	float const darken = quad.Darken ? 1.0f : quad.Blend == 25 ? 2.0f : quad.Blend == 50 ? 3.0f : quad.Blend == 75 ? 4.0f : 0.0f;

	vertices.push_back({ left, top, u0, v0, color, light, depth, darken });
	vertices.push_back({ right, top, u1, v0, color, light, depth, darken });
	vertices.push_back({ right, bottom, u1, v1, color, light, depth, darken });
	vertices.push_back({ left, top, u0, v0, color, light, depth, darken });
	vertices.push_back({ right, bottom, u1, v1, color, light, depth, darken });
	vertices.push_back({ left, bottom, u0, v1, color, light, depth, darken });
}


static bgfx::TextureHandle Upload(int width, int height, bgfx::TextureFormat::Enum format, void const * data, std::size_t bytes)
{
	std::uint64_t const flags = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT;
	return(bgfx::createTexture2D((std::uint16_t)width, (std::uint16_t)height, false, 1, format, flags, bgfx::copy(data, (std::uint32_t)bytes)));
}


bool Sprite_Renderer_Run_Terrain_Pass(TerrainPassType const & pass, std::uint16_t * color, std::uint16_t * depth)
{
	bgfx::Caps const * caps = bgfx::getCaps();
	int const limit = (int)caps->limits.maxTextureSize;

	if (!bgfx::isValid(_TerrainProgram) || !bgfx::isValid(_TerrainInitProgram)) {
		return(false);
	}
	if (pass.Width > limit || pass.Height > limit || pass.AtlasHeight > limit || pass.ColorRows > limit || pass.LightRows > limit) {
		return(false);
	}

	std::size_t const pixels = (std::size_t)pass.Width * pass.Height;

	// The first six vertices load the starting state, using the target itself as the atlas.
	std::vector<TerrainVertex> vertices;
	vertices.reserve((pass.QuadCount + 1) * 6);
	Add_Quad(vertices, { 0, 0, pass.Width, pass.Height, 0, 0, 0, 0, 0, false });
	for (std::size_t i = 0; i < pass.QuadCount; i++) {
		Add_Quad(vertices, pass.Quads[i]);
	}

	bgfx::VertexBufferHandle buffer = bgfx::createVertexBuffer(bgfx::copy(vertices.data(), (std::uint32_t)(vertices.size() * sizeof(TerrainVertex))), _TerrainLayout);

	bgfx::TextureHandle textures[] = {
		Upload(pass.Width, pass.Height, bgfx::TextureFormat::RG8, pass.Color, pixels * 2),
		Upload(pass.Width, pass.Height, bgfx::TextureFormat::RG8, pass.Depth, pixels * 2),
		Upload(pass.AtlasWidth, pass.AtlasHeight, bgfx::TextureFormat::RGBA8, pass.Atlas, (std::size_t)pass.AtlasWidth * pass.AtlasHeight * 4),
		Upload(256, pass.ColorRows, bgfx::TextureFormat::RG8, pass.ColorTables, (std::size_t)pass.ColorRows * 512),
		Upload(256, pass.LightRows, bgfx::TextureFormat::R8, pass.LightTables, (std::size_t)pass.LightRows * 256),
		Upload(pass.Width, pass.Height, bgfx::TextureFormat::R8, pass.Alpha, pixels),
	};

	std::uint16_t const width = (std::uint16_t)pass.Width;
	std::uint16_t const height = (std::uint16_t)pass.Height;
	bgfx::TextureFormat::Enum const depthformat = bgfx::isTextureValid(0, false, 1, bgfx::TextureFormat::D32F, BGFX_TEXTURE_RT_WRITE_ONLY)
		? bgfx::TextureFormat::D32F : bgfx::TextureFormat::D24S8;
	bgfx::TextureHandle const attachments[2] = {
		bgfx::createTexture2D(width, height, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT),
		bgfx::createTexture2D(width, height, false, 1, depthformat, BGFX_TEXTURE_RT_WRITE_ONLY),
	};
	bgfx::FrameBufferHandle target = bgfx::createFrameBuffer(2, attachments, true);
	bgfx::TextureHandle readback = bgfx::createTexture2D(width, height, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);

	// A copy of the color so far, for darkening quads in later layers to read.
	bgfx::TextureHandle under = bgfx::createTexture2D(width, height, false, 1, bgfx::TextureFormat::RGBA8,
			BGFX_TEXTURE_BLIT_DST | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);

	bool ready = bgfx::isValid(buffer) && bgfx::isValid(target) && bgfx::isValid(readback) && bgfx::isValid(under);
	for (bgfx::TextureHandle texture : textures) {
		ready = ready && bgfx::isValid(texture);
	}

	std::vector<std::uint8_t> result(pixels * 4);
	if (ready) {
		float projection[16];
		Backend_Build_Ortho_Projection(projection, pass.Width, pass.Height);
		bgfx::setViewFrameBuffer(VIEW_TERRAIN_COMPARE, target);
		bgfx::setViewMode(VIEW_TERRAIN_COMPARE, bgfx::ViewMode::Sequential);
		bgfx::setViewRect(VIEW_TERRAIN_COMPARE, 0, 0, width, height);
		bgfx::setViewTransform(VIEW_TERRAIN_COMPARE, nullptr, projection);

		float const size[4] = { (float)pass.Width, (float)pass.Height, (float)pass.AtlasWidth, (float)pass.AtlasHeight };
		float const rows[4] = { (float)pass.ColorRows, (float)pass.LightRows, (float)pass.DarkenMask, 0.0f };
		std::uint64_t const writecolor = BGFX_STATE_WRITE_R | BGFX_STATE_WRITE_G;
		std::uint64_t const writeall = writecolor | BGFX_STATE_WRITE_B | BGFX_STATE_WRITE_A | BGFX_STATE_WRITE_Z;

		bgfx::setUniform(_TerrainSize, size);
		bgfx::setTexture(0, _InitSamplers[0], textures[0]);
		bgfx::setTexture(1, _InitSamplers[1], textures[1]);
		bgfx::setVertexBuffer(0, buffer, 0, 6);
		bgfx::setState(writeall | BGFX_STATE_DEPTH_TEST_ALWAYS);
		bgfx::submit(VIEW_TERRAIN_COMPARE, _TerrainInitProgram);

		int layers = 1;
		for (std::size_t i = 0; i < pass.QuadCount; i++) {
			layers = pass.Quads[i].Layer >= layers ? pass.Quads[i].Layer + 1 : layers;
		}

		for (int layer = 0; layer < layers; layer++) {
			// Each layer is a frame of its own. Its copy is made before its draws.
			if (layer != 0) {
				bgfx::frame();
				bgfx::TextureRegion copy;
				copy.handle = under;
				bgfx::TextureRegion current;
				current.handle = attachments[0];
				bgfx::blit(VIEW_TERRAIN_COMPARE, copy, current);
			}

			// Neighbouring quads with the same depth rule share a submission, which keeps order.
			std::size_t first = 0;
			while (first < pass.QuadCount) {
				if (pass.Quads[first].Layer != layer) {
					first++;
					continue;
				}
				bool const depthtest = pass.Quads[first].DepthTest;
				bool const strict = pass.Quads[first].StrictDepth;
				bool const keep = pass.Quads[first].KeepDepth;
				std::size_t last = first + 1;
				while (last < pass.QuadCount && pass.Quads[last].Layer == layer
						&& pass.Quads[last].DepthTest == depthtest && pass.Quads[last].StrictDepth == strict
						&& pass.Quads[last].KeepDepth == keep) {
					last++;
				}

				// A copied render target is upside down where the origin is at the bottom.
				float const flip = layer != 0 && caps->originBottomLeft ? 1.0f : 0.0f;
				float const layerrows[4] = { rows[0], rows[1], rows[2], flip };
				bgfx::setUniform(_TerrainSize, size);
				bgfx::setUniform(_TerrainRows, layerrows);
				float const quarter[4] = { (float)pass.QuarterMask, 0.0f, 0.0f, 0.0f };
				bgfx::setUniform(_TerrainQuarter, quarter);
				for (int i = 0; i < 4; i++) {
					bgfx::setTexture((std::uint8_t)i, _TerrainSamplers[i], textures[2 + i]);
				}
				bgfx::setTexture(4, _UnderSampler, layer == 0 ? textures[0] : under);
				bgfx::setVertexBuffer(0, buffer, (std::uint32_t)((first + 1) * 6), (std::uint32_t)((last - first) * 6));
				std::uint64_t const compare = strict ? BGFX_STATE_DEPTH_TEST_LESS : BGFX_STATE_DEPTH_TEST_LEQUAL;
				bgfx::setState(depthtest ? ((keep ? writecolor : writeall) | compare) : writecolor);
				bgfx::submit(VIEW_TERRAIN_COMPARE, _TerrainProgram);
				first = last;
			}
		}

		bgfx::TextureRegion destination;
		destination.handle = readback;
		bgfx::TextureRegion source;
		source.handle = attachments[0];
		bgfx::blit(VIEW_TERRAIN_READBACK, destination, source);

		std::uint32_t const frame = bgfx::read(destination, result.data());
		while (bgfx::frame() < frame) {
		}
		bgfx::setViewFrameBuffer(VIEW_TERRAIN_COMPARE, BGFX_INVALID_HANDLE);

		for (int y = 0; y < pass.Height; y++) {
			int const row = caps->originBottomLeft ? pass.Height - 1 - y : y;
			std::uint8_t const * in = result.data() + (std::size_t)row * pass.Width * 4;
			for (int x = 0; x < pass.Width; x++, in += 4) {
				color[y * pass.Width + x] = (std::uint16_t)(in[0] | (in[1] << 8));
				depth[y * pass.Width + x] = (std::uint16_t)(in[2] | (in[3] << 8));
			}
		}
	}

	Release(buffer);
	for (bgfx::TextureHandle & texture : textures) {
		Release(texture);
	}
	Release(readback);
	Release(under);
	if (bgfx::isValid(target)) {
		bgfx::destroy(target);		// Destroys its attachments.
	}
	return(ready);
}


bool Sprite_Renderer_Run_Blend_Pass(BlendPixelType const * pixels, std::size_t count, int const shifts[6], std::uint16_t * out)
{
	int const width = 1024;
	int const height = (int)((count + width - 1) / width);
	if (!bgfx::isValid(_BlendProgram) || count == 0 || height > (int)bgfx::getCaps()->limits.maxTextureSize) {
		return(false);
	}

	// One small quad per pixel. Every value is small enough to survive as a float.
	std::vector<TerrainVertex> vertices;
	vertices.reserve(count * 6);
	for (std::size_t i = 0; i < count; i++) {
		BlendPixelType const & pixel = pixels[i];
		float const x = (float)(i % width);
		float const y = (float)(i / width);
		float const weights = (float)(pixel.Weight * 8 + pixel.Channels);
		float const other = (float)pixel.UnderWeight;
		float const a = (float)(pixel.Under[0] + pixel.Under[1] * 256);
		float const b = (float)(pixel.Under[2] + pixel.Color[0] * 256);
		float const c = (float)(pixel.Color[1] + pixel.Color[2] * 256);
		float const cov = (float)pixel.Cov;
		TerrainVertex const corners[4] = {
			{ x, y, weights, other, a, b, c, cov }, { x + 1, y, weights, other, a, b, c, cov },
			{ x + 1, y + 1, weights, other, a, b, c, cov }, { x, y + 1, weights, other, a, b, c, cov },
		};
		for (int corner : { 0, 1, 2, 0, 2, 3 }) {
			vertices.push_back(corners[corner]);
		}
	}

	bgfx::VertexBufferHandle buffer = bgfx::createVertexBuffer(bgfx::copy(vertices.data(), (std::uint32_t)(vertices.size() * sizeof(TerrainVertex))), _TerrainLayout);
	bgfx::TextureHandle const attachment = bgfx::createTexture2D((std::uint16_t)width, (std::uint16_t)height, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_RT);
	bgfx::FrameBufferHandle target = bgfx::createFrameBuffer(1, &attachment, true);
	bgfx::TextureHandle readback = bgfx::createTexture2D((std::uint16_t)width, (std::uint16_t)height, false, 1, bgfx::TextureFormat::RGBA8, BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);

	bool const ready = bgfx::isValid(buffer) && bgfx::isValid(target) && bgfx::isValid(readback);
	std::vector<std::uint8_t> result((std::size_t)width * height * 4);
	if (ready) {
		float projection[16];
		Backend_Build_Ortho_Projection(projection, width, height);
		bgfx::setViewFrameBuffer(VIEW_TERRAIN_COMPARE, target);
		bgfx::setViewRect(VIEW_TERRAIN_COMPARE, 0, 0, (std::uint16_t)width, (std::uint16_t)height);
		bgfx::setViewTransform(VIEW_TERRAIN_COMPARE, nullptr, projection);

		float divide[4] = {};
		float multiply[4] = {};
		for (int i = 0; i < 3; i++) {
			divide[i] = (float)(1 << shifts[i * 2]);
			multiply[i] = (float)(1 << shifts[i * 2 + 1]);
		}
		bgfx::setUniform(_BlendDivide, divide);
		bgfx::setUniform(_BlendMultiply, multiply);
		bgfx::setVertexBuffer(0, buffer);
		bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
		bgfx::submit(VIEW_TERRAIN_COMPARE, _BlendProgram);

		bgfx::TextureRegion destination;
		destination.handle = readback;
		bgfx::TextureRegion source;
		source.handle = attachment;
		bgfx::blit(VIEW_TERRAIN_READBACK, destination, source);

		std::uint32_t const frame = bgfx::read(destination, result.data());
		while (bgfx::frame() < frame) {
		}
		bgfx::setViewFrameBuffer(VIEW_TERRAIN_COMPARE, BGFX_INVALID_HANDLE);

		for (std::size_t i = 0; i < count; i++) {
			std::size_t const row = i / width;
			std::size_t const at = (bgfx::getCaps()->originBottomLeft ? height - 1 - row : row) * width + i % width;
			out[i] = (std::uint16_t)(result[at * 4] | (result[at * 4 + 1] << 8));
		}
	}

	Release(buffer);
	Release(readback);
	if (bgfx::isValid(target)) {
		bgfx::destroy(target);
	}
	return(ready);
}
