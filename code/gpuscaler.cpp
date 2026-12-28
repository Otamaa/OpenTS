/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The filter shaders are ported from the Tiberian Sun Definitive Edition renderer; see
// THIRD_PARTY_NOTICES.md. The build compiles them into the headers included below.

#include "gpuscaler.h"

#include <cstddef>
#include <cstdint>

#include "glsl/vs_scaler.sc.bin.h"
#include "glsl/fs_scaler_basic.sc.bin.h"
#include "glsl/fs_scaler_xbr.sc.bin.h"
#include "glsl/fs_scaler_xbrz.sc.bin.h"
#include "spirv/vs_scaler.sc.bin.h"
#include "spirv/fs_scaler_basic.sc.bin.h"
#include "spirv/fs_scaler_xbr.sc.bin.h"
#include "spirv/fs_scaler_xbrz.sc.bin.h"
#if defined(_WIN32)
#include "dxbc/vs_scaler.sc.bin.h"
#include "dxbc/fs_scaler_basic.sc.bin.h"
#include "dxbc/fs_scaler_xbr.sc.bin.h"
#include "dxbc/fs_scaler_xbrz.sc.bin.h"
#endif


struct ScalerShaderClass
{
	std::uint8_t const * Data = nullptr;
	std::size_t Size = 0;

	bgfx::ShaderHandle Create(void) const
	{
		if (Data == nullptr) {
			return BGFX_INVALID_HANDLE;
		}
		return(bgfx::createShader(bgfx::makeRef(Data, static_cast<std::uint32_t>(Size))));
	}
};


struct ScalerShaderSetClass
{
	ScalerShaderClass Vertex;
	ScalerShaderClass Basic;
	ScalerShaderClass Xbr;
	ScalerShaderClass Xbrz;
};


#define SCALER_SET(suffix) ScalerShaderSetClass{ \
	{vs_scaler_##suffix, sizeof(vs_scaler_##suffix)}, \
	{fs_scaler_basic_##suffix, sizeof(fs_scaler_basic_##suffix)}, \
	{fs_scaler_xbr_##suffix, sizeof(fs_scaler_xbr_##suffix)}, \
	{fs_scaler_xbrz_##suffix, sizeof(fs_scaler_xbrz_##suffix)}}


// Direct3D 12 has no entry, so it presents without the filters.
static ScalerShaderSetClass Shader_Set(bgfx::RendererType::Enum renderer)
{
	switch (renderer) {
#if defined(_WIN32)
		case bgfx::RendererType::Direct3D11:
			return(SCALER_SET(dxbc));
#endif
		case bgfx::RendererType::Vulkan:
			return(SCALER_SET(spv));

		case bgfx::RendererType::OpenGL:
			return(SCALER_SET(glsl));

		default:
			return(ScalerShaderSetClass{});
	}
}


static bgfx::ProgramHandle Create_Program(ScalerShaderClass const & vertex, ScalerShaderClass const & fragment)
{
	bgfx::ShaderHandle const vs = vertex.Create();
	bgfx::ShaderHandle const fs = fragment.Create();

	if (!bgfx::isValid(vs) || !bgfx::isValid(fs)) {
		if (bgfx::isValid(vs)) {
			bgfx::destroy(vs);
		}
		if (bgfx::isValid(fs)) {
			bgfx::destroy(fs);
		}
		return BGFX_INVALID_HANDLE;
	}
	return(bgfx::createProgram(vs, fs, true));
}


void GpuScalerClass::Init(bgfx::RendererType::Enum renderer)
{
	ScalerShaderSetClass const set = Shader_Set(renderer);

	Programs[FAMILY_BASIC] = Create_Program(set.Vertex, set.Basic);
	Programs[FAMILY_XBR] = Create_Program(set.Vertex, set.Xbr);
	Programs[FAMILY_XBRZ] = Create_Program(set.Vertex, set.Xbrz);
	SizeUniform = bgfx::createUniform("u_scaleSize", bgfx::UniformType::Vec4);
	ParamUniform = bgfx::createUniform("u_scaleParam", bgfx::UniformType::Vec4);
	WorldUniform = bgfx::createUniform("u_scaleWorld", bgfx::UniformType::Vec4);
	LayerSampler = bgfx::createUniform("s_layer", bgfx::UniformType::Sampler);

	static std::uint32_t const clear = 0;
	EmptyLayer = bgfx::createTexture2D(1, 1, false, 1, bgfx::TextureFormat::BGRA8, 0, bgfx::makeRef(&clear, sizeof(clear)));
}


void GpuScalerClass::Shutdown(void)
{
	for (bgfx::ProgramHandle & program : Programs) {
		if (bgfx::isValid(program)) {
			bgfx::destroy(program);
			program = BGFX_INVALID_HANDLE;
		}
	}
	if (bgfx::isValid(SizeUniform)) {
		bgfx::destroy(SizeUniform);
		SizeUniform = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(ParamUniform)) {
		bgfx::destroy(ParamUniform);
		ParamUniform = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(WorldUniform)) {
		bgfx::destroy(WorldUniform);
		WorldUniform = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(LayerSampler)) {
		bgfx::destroy(LayerSampler);
		LayerSampler = BGFX_INVALID_HANDLE;
	}
	if (bgfx::isValid(EmptyLayer)) {
		bgfx::destroy(EmptyLayer);
		EmptyLayer = BGFX_INVALID_HANDLE;
	}
}


void GpuScalerClass::Bind_Layer(bgfx::TextureHandle layer) const
{
	bgfx::setTexture(1, LayerSampler, bgfx::isValid(layer) ? layer : EmptyLayer,
		BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP | BGFX_SAMPLER_POINT);
}


bgfx::ProgramHandle GpuScalerClass::Prepare(RequestType const & request) const
{
	bool const enlarged = request.DestWidth > request.SourceWidth || request.DestHeight > request.SourceHeight;
	if (request.SourceWidth <= 0 || request.SourceHeight <= 0 || !ScaleFilter::Is_Active(request.Filter, request.Sharpness, enlarged)) {
		return BGFX_INVALID_HANDLE;
	}

	FamilyType family = FAMILY_BASIC;
	float mode = 0.0f;
	switch (enlarged ? request.Filter : ScaleFilter::SCALE_FILTER_NONE) {
		case ScaleFilter::SCALE_FILTER_CATMULL_ROM:
			mode = 2.0f;
			break;

		case ScaleFilter::SCALE_FILTER_LANCZOS2:
			mode = 3.0f;
			break;

		case ScaleFilter::SCALE_FILTER_XBR:
			family = FAMILY_XBR;
			mode = 1.0f;
			break;

		case ScaleFilter::SCALE_FILTER_XBR_NOBLEND:
			family = FAMILY_XBR;
			break;

		case ScaleFilter::SCALE_FILTER_XBRZ:
			family = FAMILY_XBRZ;
			break;

		default:
			break;
	}

	if (!bgfx::isValid(Programs[family])) {
		return BGFX_INVALID_HANDLE;
	}

	float const size[4] = {
		static_cast<float>(request.SourceWidth),
		static_cast<float>(request.SourceHeight),
		static_cast<float>(request.DestWidth) / static_cast<float>(request.SourceWidth),
		static_cast<float>(request.DestHeight) / static_cast<float>(request.SourceHeight),
	};
	float const param[4] = {
		mode,
		static_cast<float>(ScaleFilter::Clamp_Sharpness(request.Sharpness)) / 100.0f,
		request.Ramp,
		0.0f,
	};
	bgfx::setUniform(SizeUniform, size);
	bgfx::setUniform(ParamUniform, param);

	float const world[4] = {
		static_cast<float>(request.WorldLeft),
		static_cast<float>(request.WorldTop),
		static_cast<float>(request.WorldRight),
		static_cast<float>(request.WorldBottom),
	};
	bgfx::setUniform(WorldUniform, world);
	return(Programs[family]);
}
