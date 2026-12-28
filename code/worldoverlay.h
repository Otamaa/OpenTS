/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "worldlayer.h"

#include "rect.h"
class Surface;


extern WorldLayerClass WorldLayer;


// Marks whatever is drawn on the composite surface during its lifetime as interface.
// Scopes must not nest.
class OverlayScopeClass
{
	public:
		explicit OverlayScopeClass(Surface * surface, bool wanted = true);
		~OverlayScopeClass(void);

		OverlayScopeClass(OverlayScopeClass const &) = delete;
		OverlayScopeClass & operator = (OverlayScopeClass const &) = delete;

	private:
		Surface * Target = nullptr;
};


// Forgets the last frame's marks. Call before a frame is composed.
void World_Overlay_New_Frame(void);

// Records the frame just copied from the composite surface to the visible one.
void World_Overlay_Capture(Surface * surface, Rect const & dest, Rect const & source);
