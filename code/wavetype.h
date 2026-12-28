/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "abstype.h"

#include "wave.hh"

class CCINIClass;


// The shape, timing and color of one kind of wave.
class WaveTypeClass : public AbstractTypeClass
{
	MEMORY_POOL_GLUE(WaveTypeClass)

		typedef AbstractTypeClass BASECLASS;

	public:
		WaveTypeClass(char const * ininame = NULL);
		virtual ~WaveTypeClass(void) override;

		virtual ClassID Class_ID(void) const override;
		virtual RTTIType Fetch_RTTI(void) const override {return(RTTI_WAVETYPE);}
		virtual void Serialize(SaveStreamClass & stream) override;
		virtual void Compute_CRC(CRCEngine & crc) const override;

		virtual bool Read_INI(CCINIClass const & ini) override;

		// Creates the built-in waves. WaveTypes must be empty.
		static void Create_Builtin(void);

		static WaveTypeClass * Find_Or_Make(char const * name);

		// Returns WAVE_NONE for a name no wave has.
		static WaveType From_Name(char const * name);

		// Sets the behavior and gives every other member that behavior's usual value.
		void Set_Behavior(WaveBehaviorType behavior);

		WaveBehaviorType Behavior;

		// Half the size of the wave's outline along and across the line of fire, in leptons.
		int HalfLength;
		int HalfWidth;

		// How far past the target the wave reaches, as a fraction of the distance to it.
		double LengthFactor;

		// Leptons added to the height of the far end.
		int TargetHeight;

		// Frames a sonic wave lives for.
		int Duration;

		// Cells between firer and target beyond which a sonic wave breaks off.
		double Range;

		// A laser wave starts at Intensity, loses FadeRate each frame and ends below Cutoff.
		int Intensity;
		int FadeRate;
		int Cutoff;

		// Percentage of the brightening applied to red, green and blue.
		int TintRed;
		int TintGreen;
		int TintBlue;
};
