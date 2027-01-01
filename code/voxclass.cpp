/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "voxclass.h"

#include "ccini.h"
#include "ccfile.h"

#include <algorithm>
#include <cstring>
#include <vector>

#include "side.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"

static std::vector<VoxEntryClass> VoxLines;
static std::unique_ptr<CCINIClass> VoxINI;

static char const * const PRIORITY_KEYS[] = {"LOW", "NORMAL", "IMPORTANT", "CRITICAL"};
static char const * const TYPE_KEYS[] = {"STANDARD", "QUEUE", "INTERRUPT", "QUEUED_INTERRUPT"};

static int Match_Keyword(std::string const & text, char const * const * keys, int count, int fallback)
{
	for (int i = 0; i < count; i++) {
		if (_stricmp(text.c_str(), keys[i]) == 0) {
			return(i);
		}
	}
	return(fallback);
}


static void Read_Line(CCINIClass const & ini, VoxEntryClass & line)
{
	char const * const section = line.Name.c_str();
	if (!ini.Is_Present(section)) {
		return;
	}
	line.Volume = (float)ini.Get_Float(section, "Volume", line.Volume);
	line.Priority = (VoxLinePriority)Match_Keyword(ini.Get_String(section, "Priority", ""), PRIORITY_KEYS, 4, line.Priority);
	line.Type = (VoxLineType)Match_Keyword(ini.Get_String(section, "Type", ""), TYPE_KEYS, 4, line.Type);
	line.IsSpeech = ini.Get_Bool(section, "IsConsideredSpeech", line.Name.find("EVA_") != std::string::npos);

	line.Files.resize(Sides.Count());

	for (int side = 0; side < (int)Sides.Count(); side++) {
		line.Files[side] = ini.Get_String(section, Sides[side]->IniName.c_str(), line.Files[side].c_str());
	}
}

void Parse_Vox_List()
{
	if (!VoxINI) return;

	for (auto & vox : VoxLines) {
		Read_Line(*VoxINI, vox);
	}
}

// put together the list first 
void Init_Vox_List(CCFileClass & file)
{
	if (!VoxINI) VoxINI = std::make_unique<CCINIClass>();

	if (!VoxINI->Load(file, false)) {
		return;
	}

	char const * const SECTION = "DialogList";
	if (!VoxINI->Is_Present(SECTION)) {
		return;
	}
	int const count = VoxINI->Entry_Count(SECTION);
	for (int i = 0; i < count; i++) {
		char name[64];
		if (VoxINI->Get_String(SECTION, VoxINI->Get_Entry(SECTION, i), "", name, sizeof(name)) == 0) {
			continue;
		}
		VoxLines.emplace_back().Name = name;
	}
}


void Free_Vox_List(void)
{
	VoxLines.clear();
	VoxINI.reset(nullptr);
}


int Vox_List_Count(void)
{
	return((int)VoxLines.size());
}


VoxType Vox_From_Name(char const * name)
{
	if (name == NULL) {
		return(VOX_NONE);
	}
	auto const found = std::ranges::find_if(VoxLines, [name](VoxEntryClass const & line) { return(_stricmp(name, line.Name.c_str()) == 0); });
	return (found == VoxLines.end() ? VOX_NONE : (VoxType)(int)(found - VoxLines.begin()));
}


VoxEntryClass const * Vox_Line(VoxType voice)
{
	int const index = (int)voice;
	if (index < 0 || index >= (int)VoxLines.size()) {
		return(NULL);
	}
	return(&VoxLines[index]);
}


char const * Vox_File(VoxEntryClass const & line)
{
	assert(PlayerPtr);

	auto idx = PlayerPtr->Class->EVAIndex;
	if (idx < 0 || idx >= (int)line.Files.size()) {
		idx = 0;
	}

	if (!line.Files[idx].empty()) {
		return(line.Files[idx].c_str());
	}
	return(NULL);
}
