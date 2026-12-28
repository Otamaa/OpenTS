/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "scalefilter.h"

#include <bgfx/bgfx.h>


// The GPU programs that draw the game's frame into the window through a scale filter.
// Only the renderer includes this header.
class GpuScalerClass
{
	public:
		struct RequestType {
			ScaleFilter::Type Filter;
			int Sharpness;
			float Ramp;		// Blend steepness between texels: 1 is bilinear, large is nearest.
			int SourceWidth;
			int SourceHeight;
			int DestWidth;
			int DestHeight;
			int WorldLeft;
			int WorldTop;
			int WorldRight;
			int WorldBottom;
		};

		// Creates what the renderer in use has shaders for. A filter without a program
		// is reported as unavailable by Prepare.
		void Init(bgfx::RendererType::Enum renderer);
		void Shutdown(void);

		// Sets the uniforms for the next submit and returns its program. An invalid
		// handle means the caller draws the frame without a filter.
		bgfx::ProgramHandle Prepare(RequestType const & request) const;

		// Binds the interface layer for the next submit, or an empty one when the
		// handle is invalid.
		void Bind_Layer(bgfx::TextureHandle layer) const;

	private:
		enum FamilyType {
			FAMILY_BASIC,
			FAMILY_XBR,
			FAMILY_XBRZ,
			FAMILY_COUNT
		};

		bgfx::ProgramHandle Programs[FAMILY_COUNT] = {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE};
		bgfx::UniformHandle SizeUniform = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle ParamUniform = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle WorldUniform = BGFX_INVALID_HANDLE;
		bgfx::UniformHandle LayerSampler = BGFX_INVALID_HANDLE;
		bgfx::TextureHandle EmptyLayer = BGFX_INVALID_HANDLE;
};
