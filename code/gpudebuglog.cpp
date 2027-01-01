/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "gpudebuglog.h"

#include "dbgprint.h"

#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>


static std::size_t const LINE_LIMIT = 200;

static std::vector<std::string> _Lines;
static bool _Enabled = false;
static bool _CompareRequested = false;
static bool _ParticlesRequested = false;


void GPU_Debug_Log_Enable(bool enabled)
{
	_Enabled = enabled;
}


bool GPU_Debug_Log_Enabled(void)
{
	return(_Enabled);
}


void GPU_Debug_Log(char const * format, ...)
{
	if (!_Enabled) {
		return;
	}

	char line[256];
	va_list args;
	va_start(args, format);
	std::vsnprintf(line, sizeof(line), format, args);
	va_end(args);

	if (_Lines.size() >= LINE_LIMIT) {
		_Lines.erase(_Lines.begin());
	}
	_Lines.push_back(line);
	DebugString("%s\n", line);
}


std::size_t GPU_Debug_Log_Count(void)
{
	return(_Lines.size());
}


char const * GPU_Debug_Log_Line(std::size_t index)
{
	return(index < _Lines.size() ? _Lines[index].c_str() : "");
}


void GPU_Debug_Request_Compare(void)
{
	_CompareRequested = _Enabled;
}


bool GPU_Debug_Take_Compare_Request(void)
{
	bool const requested = _CompareRequested;
	_CompareRequested = false;
	return(requested);
}


void GPU_Debug_Request_Particle_Compare(void)
{
	_ParticlesRequested = _Enabled;
}


bool GPU_Debug_Take_Particle_Request(void)
{
	bool const requested = _ParticlesRequested;
	_ParticlesRequested = false;
	return(requested);
}
