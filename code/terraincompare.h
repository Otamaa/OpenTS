/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once


class Surface;

// Debug comparison of the GPU terrain pass with the software one. Call Begin before the
// terrain is drawn and End after it. Neither changes the software renderer's buffers.
// Permits one more comparison after the session's limit is used up.
void Terrain_Compare_Allow_One(void);

void Terrain_Compare_Begin(Surface & surface);
void Terrain_Compare_End(Surface & surface);
