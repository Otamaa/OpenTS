/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "vox.hh"

#include <string>
#include <vector>

class CCFileClass;


// Same order as in Yuri's Revenge.
enum VoxLinePriority {
	VOX_LINE_LOW,
	VOX_LINE_NORMAL,
	VOX_LINE_IMPORTANT,
	VOX_LINE_CRITICAL
};

enum VoxLineType {
	VOX_LINE_STANDARD,
	VOX_LINE_QUEUE,
	VOX_LINE_INTERRUPT,
	VOX_LINE_QUEUED_INTERRUPT
};


// One speech line of [DialogList].
class VoxEntryClass
{
	public:
		std::string Name;
		std::vector<std::string> Files;
		bool IsSpeech = false;
		float Volume = 1.0f;	// Read, but not applied. No use of it was found in the reference.
		VoxLinePriority Priority = VOX_LINE_NORMAL;
		VoxLineType Type = VOX_LINE_STANDARD;
};


// Lines from the INI get the numbers from VOX_COUNT on, so they work wherever a VoxType does.
void Init_Vox_List(CCFileClass & file);
void Parse_Vox_List();
void Free_Vox_List(void);
int Vox_List_Count(void);
VoxType Vox_From_Name(char const * name);
VoxEntryClass const * Vox_Line(VoxType voice); // Null for the built-in lines.
char const * Vox_File(VoxEntryClass const & line); // Of the current side. Can be empty.
