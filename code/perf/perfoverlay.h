/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once


// The performance overlay. It is drawn with Dear ImGui and takes no input.

enum PerfOverlayMode {
	PERF_OVERLAY_OFF,
	PERF_OVERLAY_COMPACT,
	PERF_OVERLAY_FRAME,
	PERF_OVERLAY_SIMULATION,
	PERF_OVERLAY_MEMORY,
	PERF_OVERLAY_COUNT
};


void Perf_Overlay_Cycle(void);		// Off, compact, frame, simulation, memory, off.
void Perf_Overlay_Move(void);		// Bottom left, bottom right, top right of the game view.
void Perf_Overlay_Hide(void);
bool Perf_Overlay_Shown(void);
bool Perf_Overlay_Redraw_Due(void);	// True a few times a second while shown.
void Perf_Overlay_Draw(void);		// Call between NewFrame and Render.
