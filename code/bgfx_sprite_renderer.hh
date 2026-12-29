/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once


// The GPU sprite path's renderer side. Callers need no bgfx headers.

// Call after bgfx has started. On failure the path draws nothing.
bool Sprite_Renderer_Init(void);

// Call before bgfx shuts down.
void Sprite_Renderer_Shutdown(void);

// Draws the validation quad at (8, 8) in game pixels. The destination rectangle is where
// the game frame lands in the window, in physical pixels.
void Sprite_Renderer_Draw_Test_Quad(int destx, int desty, int destwidth, int destheight, int framewidth, int frameheight);
