/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <vector>


struct LayerRectClass
{
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
};


// Tells the battlefield apart from what is drawn over it, so the scale filters can leave
// the interface alone. All surfaces are 16 bit 565 and pitches are in bytes.
//
// The composite surface is bracketed around each overlay draw, which records the pixels
// that changed and what lay under them. Capture then notes what the battlefield should
// look like in the frame, and Build reports every pixel that differs from that, or was
// recorded as overlay, together with the battlefield pixel beneath.
class WorldLayerClass
{
	public:
		void Set_Enabled(bool enabled) {Enabled = enabled;}
		bool Is_Enabled(void) const {return(Enabled);}

		void Reset_Marks(int width, int height);
		void Begin_Overlay(void const * pixels, int pitch, int width, int height);
		void End_Overlay(void const * pixels, int pitch);

		// Call once the composite's source rectangle has been copied to the frame's dest
		// rectangle. world is the battlefield in frame coordinates.
		void Capture(void const * frame, int pitch, int width, int height, LayerRectClass const & dest, LayerRectClass const & source, LayerRectClass const & world);

		// Fills layer with one BGRA value per frame pixel: opaque, holding the battlefield
		// color, where the interface covers it, and zero elsewhere. Returns the battlefield
		// rectangle, which is empty until a frame of this size has been captured.
		LayerRectClass Build(void const * frame, int pitch, int width, int height, std::vector<std::uint32_t> & layer) const;

	private:
		bool Enabled = false;

		int MarkWidth = 0;
		int MarkHeight = 0;
		std::vector<std::uint8_t> Marked;
		std::vector<std::uint16_t> Under;
		std::vector<std::uint16_t> Before;

		int FrameWidth = 0;
		int FrameHeight = 0;
		LayerRectClass World;
		std::vector<std::uint8_t> FrameMarked;
		std::vector<std::uint16_t> Expected;
};
