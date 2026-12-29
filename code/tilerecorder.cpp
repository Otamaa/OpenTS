/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "tilerecorder.h"

#include <vector>


static std::vector<TileDrawRecordType> _Records;
static bool _Enabled = false;
static bool _Recording = false;
static int _OtherDraws = 0;


void Tile_Recorder_Enable(bool enabled)
{
	_Enabled = enabled;
	_Recording = false;
	_Records.clear();
}


void Tile_Recorder_Begin_Pass(void)
{
	if (_Enabled) {
		_Records.clear();
		_OtherDraws = 0;
		_Recording = true;
	}
}


void Tile_Recorder_End_Pass(void)
{
	_Recording = false;
}


bool Tile_Recorder_Is_Recording(void)
{
	return(_Recording);
}


void Tile_Recorder_Add(TileDrawRecordType const & record)
{
	if (_Recording) {
		_Records.push_back(record);
	}
}


TileDrawRecordType const * Tile_Recorder_Records(void)
{
	return(_Records.data());
}


std::size_t Tile_Recorder_Count(void)
{
	return(_Records.size());
}


void Tile_Recorder_Note_Other_Draw(void)
{
	if (_Recording) {
		_OtherDraws++;
	}
}


int Tile_Recorder_Other_Draws(void)
{
	return(_OtherDraws);
}
