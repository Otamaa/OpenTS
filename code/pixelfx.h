/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 ra2-decomp contributors
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rgb.h"

class TiberiumClass;


/*
 * One glint on a Tiberium cell. It waits for a random delay, brightens from the type's dim
 * color to its peak color, fades back, and is then restarted.
 */
class PixelFXClass
{
	public:
		explicit PixelFXClass(TiberiumClass const & tiberium);

		void Init(TiberiumClass const & tiberium);
		void Update(int elapsed);
		bool Expire(int elapsed);

		bool Is_Finished(void) const {return(Phase >= PHASE_END);}
		RGBClass const & Current_Color(void) const {return(Current);}

		// Pixel offset from the center of the cell.
		int Offset_X(void) const {return(OffsetX);}
		int Offset_Y(void) const {return(OffsetY);}

	private:
		// The glint is brightest at the half phase and ends at the end phase.
		static constexpr int PHASE_SHIFT = 12;
		static constexpr int PHASE_HALF = 1 << PHASE_SHIFT;
		static constexpr int PHASE_END = PHASE_HALF * 2;

		RGBClass Current;
		RGBClass Peak;
		RGBClass Dim;
		int Phase = 0;
		int Rate = 0;
		int OffsetX = 0;
		int OffsetY = 0;
		int Life = 0;
};
