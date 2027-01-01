/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>


// The GPU path's session report, shown by the developer overlay. It is on only when the
// DebugGPURendering setting is, and it works in every build.
void GPU_Debug_Log_Enable(bool enabled);
bool GPU_Debug_Log_Enabled(void);

// Adds one line, without a newline, and copies it to the debug log.
void GPU_Debug_Log(char const * format, ...);

// The report window asks for a comparison, and the renderer takes the request once.
void GPU_Debug_Request_Compare(void);
bool GPU_Debug_Take_Compare_Request(void);

// The same for a comparison that waits for a frame with particle pixels in it.
void GPU_Debug_Request_Particle_Compare(void);
bool GPU_Debug_Take_Particle_Request(void);

std::size_t GPU_Debug_Log_Count(void);
char const * GPU_Debug_Log_Line(std::size_t index);
