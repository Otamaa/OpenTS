/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "worldoverlay.h"

#include "_rect.h"
#include "_surface.h"
#include "rect.h"
#include "surface.h"


WorldLayerClass WorldLayer;


OverlayScopeClass::OverlayScopeClass(Surface * surface, bool wanted)
{
	if (!wanted || !WorldLayer.Is_Enabled() || surface == NULL || surface != CompositeSurface) {
		return;
	}

	void const * pixels = surface->Lock();
	if (pixels == NULL) {
		return;
	}
	Target = surface;
	WorldLayer.Begin_Overlay(pixels, surface->Stride(), surface->Get_Width(), surface->Get_Height());
	surface->Unlock();
}


OverlayScopeClass::~OverlayScopeClass(void)
{
	if (Target == nullptr) {
		return;
	}

	void const * pixels = Target->Lock();
	if (pixels != NULL) {
		WorldLayer.End_Overlay(pixels, Target->Stride());
		Target->Unlock();
	}
}


void World_Overlay_New_Frame(void)
{
	if (WorldLayer.Is_Enabled() && CompositeSurface != NULL) {
		WorldLayer.Reset_Marks(CompositeSurface->Get_Width(), CompositeSurface->Get_Height());
	}
}


void World_Overlay_Capture(Surface * surface, Rect const & dest, Rect const & source)
{
	if (!WorldLayer.Is_Enabled() || surface == NULL || surface != CompositeSurface || VisibleSurface == NULL) {
		return;
	}

	void const * pixels = VisibleSurface->Lock();
	if (pixels == NULL) {
		return;
	}

	LayerRectClass const world = {
		TacticalRect.X + dest.X - source.X, TacticalRect.Y + dest.Y - source.Y, TacticalRect.Width, TacticalRect.Height,
	};
	WorldLayer.Capture(pixels, VisibleSurface->Stride(), VisibleSurface->Get_Width(), VisibleSurface->Get_Height(),
		{dest.X, dest.Y, dest.Width, dest.Height}, {source.X, source.Y, source.Width, source.Height}, world);
	VisibleSurface->Unlock();
}
