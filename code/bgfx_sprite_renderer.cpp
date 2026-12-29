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
#include <bgfx/embedded_shader.h>
#include <cstddef>
#include <cstdint>

#include "glsl/vs_sprite.sc.bin.h"
#include "glsl/fs_sprite.sc.bin.h"
#include "spirv/vs_sprite.sc.bin.h"
#include "spirv/fs_sprite.sc.bin.h"
#if defined(_WIN32)
#include "dxbc/vs_sprite.sc.bin.h"
#include "dxbc/fs_sprite.sc.bin.h"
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


// Direct3D 12 has no shaders here, as with the scale filters.
static bgfx::ProgramHandle Create_Program(void)
{
	std::uint8_t const * vs = nullptr;
	std::uint8_t const * fs = nullptr;
	std::uint32_t vssize = 0;
	std::uint32_t fssize = 0;

#define SPRITE_SET(suffix) \
	vs = vs_sprite_##suffix; vssize = sizeof(vs_sprite_##suffix); \
	fs = fs_sprite_##suffix; fssize = sizeof(fs_sprite_##suffix)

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
			return BGFX_INVALID_HANDLE;
	}
#undef SPRITE_SET

	bgfx::ShaderHandle const vertex = bgfx::createShader(bgfx::makeRef(vs, vssize));
	bgfx::ShaderHandle const fragment = bgfx::createShader(bgfx::makeRef(fs, fssize));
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


bool Sprite_Renderer_Init(void)
{
	_Layout.begin()
		.add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		.add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
		.end();

	_Program = Create_Program();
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


void Sprite_Renderer_Shutdown(void)
{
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
