/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once


enum BgfxViewType : unsigned short
{
	VIEW_PRESCALE,
	VIEW_PRESENT,
	VIEW_SPRITE,
	VIEW_UI,
	VIEW_DEV,
	VIEW_TERRAIN_COMPARE,
	VIEW_TERRAIN_READBACK,	// Blits run before their view's draws, so they need their own.
};
