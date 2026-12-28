/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "nameindex.h"

#include "wavetype.h"

#include "ccini.h"
#include "classids.h"
#include "crc.h"
#include "dbgprint.h"
#include "findmake.h"
#include "globals.h"
#include "savestream.h"
#include "tracker.h"
#include "vector.h"

#include <algorithm>
#include <cassert>
#include <cstdio>
#include <string>


static char const * const BehaviorName[] = {
	"Sonic",
	"Laser",
	"Magnetic"
};


WaveTypeClass::WaveTypeClass(char const * ininame) :
	BASECLASS(ininame)
{
	Set_Behavior(WAVE_BEHAVIOR_LASER);
	Create_ID();
	WaveTypes.Add(this);
}


WaveTypeClass::~WaveTypeClass(void)
{
	Detach_This_From_All(this);
	WaveTypes.Delete(this);
}


void WaveTypeClass::Set_Behavior(WaveBehaviorType behavior)
{
	Behavior = behavior;
	Duration = 100;
	Range = 6.0;
	Intensity = 160;
	FadeRate = 6;
	Cutoff = 32;

	switch (behavior) {
		case WAVE_BEHAVIOR_SONIC:
			HalfLength = 30;
			HalfWidth = 100;
			LengthFactor = 1.0;
			TargetHeight = 50;
			TintRed = 0;
			TintGreen = 100;
			TintBlue = 100;
			break;

		case WAVE_BEHAVIOR_LASER:
			HalfLength = 27;
			HalfWidth = 34;
			LengthFactor = 1.05;
			TargetHeight = 0;
			TintRed = 100;
			TintGreen = 0;
			TintBlue = 0;
			break;

		case WAVE_BEHAVIOR_MAGNETIC:
			HalfLength = 0;
			HalfWidth = 50;
			LengthFactor = 1.0;
			TargetHeight = 50;
			TintRed = 50;
			TintGreen = 0;
			TintBlue = 400;
			break;
	}
}


void WaveTypeClass::Create_Builtin(void)
{
	assert(WaveTypes.Count() == 0);

	// The order matches WaveType.
	(new WaveTypeClass("SonicWave"))->Set_Behavior(WAVE_BEHAVIOR_SONIC);

	WaveTypeClass * big = new WaveTypeClass("BigLaserWave");
	big->HalfLength = 34;
	big->HalfWidth = 44;

	new WaveTypeClass("LaserWave");
	(new WaveTypeClass("MagnetronWave"))->Set_Behavior(WAVE_BEHAVIOR_MAGNETIC);
}


WaveTypeClass * WaveTypeClass::Find_Or_Make(char const * name)
{
	return(TFind_Or_Make<WaveTypeClass>(name, WaveTypes));
}


WaveType WaveTypeClass::From_Name(char const * name)
{
	static NameIndexClass index;
	int const found = index.Find(WaveTypes, name);
	return(found < 0 ? WAVE_NONE : WaveType(found));
	return(WAVE_NONE);
}


/// <summary>
/// Reads the wave's section. A Behavior that differs from the current one first resets every
/// other value to that behavior's defaults. A built-in wave keeps its behavior.
/// </summary>
/// <returns>bool; Was a section for this wave present?</returns>
bool WaveTypeClass::Read_INI(CCINIClass const & ini)
{
	if (!BASECLASS::Read_INI(ini)) {
		return(false);
	}

	std::string const behavior = ini.Get_String(Name(), "Behavior");
	if (!behavior.empty() && WaveTypes.ID(this) >= WAVE_BUILTIN_COUNT) {
		int index = 0;
		while (index < 3 && stricmp(behavior.c_str(), BehaviorName[index]) != 0) {
			index++;
		}
		if (index == 3) {
			DebugString("[%s] Behavior=%s is unknown; ignored.\n", Name(), behavior.c_str());
		} else if (index != Behavior) {
			Set_Behavior(WaveBehaviorType(index));
		}
	}

	// The drawing tables limit the size and life of a wave.
	HalfLength = std::clamp(ini.Get_Int(Name(), "HalfLength", HalfLength), 0, 256);
	HalfWidth = std::clamp(ini.Get_Int(Name(), "HalfWidth", HalfWidth), 1, 256);
	LengthFactor = std::clamp(ini.Get_Float(Name(), "LengthFactor", LengthFactor), 1.0, 2.0);
	TargetHeight = ini.Get_Int(Name(), "TargetHeight", TargetHeight);
	Duration = std::clamp(ini.Get_Int(Name(), "Duration", Duration), 20, 100);
	Range = ini.Get_Float(Name(), "Range", Range);
	Intensity = std::clamp(ini.Get_Int(Name(), "Intensity", Intensity), 0, 255);
	FadeRate = std::max(ini.Get_Int(Name(), "FadeRate", FadeRate), 1);
	Cutoff = std::max(ini.Get_Int(Name(), "Cutoff", Cutoff), 0);

	std::string const tint = ini.Get_String(Name(), "Tint");
	int red, green, blue;
	if (!tint.empty() && std::sscanf(tint.c_str(), "%d,%d,%d", &red, &green, &blue) == 3) {
		TintRed = std::clamp(red, 0, 1000);
		TintGreen = std::clamp(green, 0, 1000);
		TintBlue = std::clamp(blue, 0, 1000);
	}

	return(true);
}


void WaveTypeClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc((int)Behavior);
	crc(HalfLength);
	crc(HalfWidth);
	crc(LengthFactor);
	crc(TargetHeight);
	crc(Duration);
	crc(Range);
	crc(Intensity);
	crc(FadeRate);
	crc(Cutoff);
	crc(TintRed);
	crc(TintGreen);
	crc(TintBlue);
}


ClassID WaveTypeClass::Class_ID(void) const
{
	return(ClassID_WaveTypeClass);
}


void WaveTypeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Behavior);
	stream.Serialize(HalfLength);
	stream.Serialize(HalfWidth);
	stream.Serialize(LengthFactor);
	stream.Serialize(TargetHeight);
	stream.Serialize(Duration);
	stream.Serialize(Range);
	stream.Serialize(Intensity);
	stream.Serialize(FadeRate);
	stream.Serialize(Cutoff);
	stream.Serialize(TintRed);
	stream.Serialize(TintGreen);
	stream.Serialize(TintBlue);
}
