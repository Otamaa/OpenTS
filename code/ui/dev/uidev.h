/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "win.h"

class UIRmlRenderClass;


bool UIDev_Active(void);
// True if anything is drawn, including overlays that take no input.
bool UIDev_Visible(void);
bool UIDev_Perf_Redraw_Due(void);
void UIDev_Cycle_Perf(UIRmlRenderClass const & render);
void UIDev_Move_Perf(void);
void UIDev_Toggle(UIRmlRenderClass const & render);
void UIDev_Toggle_Assets(UIRmlRenderClass const & render);
// Opens the report windows that settings ask for.
void UIDev_Open_Reports(UIRmlRenderClass const & render);
void UIDev_Tick(void);
void UIDev_Render(UIRmlRenderClass & render);
void UIDev_Shutdown(UIRmlRenderClass & render);

void UIDev_Mouse_Position(int x, int y);
bool UIDev_Mouse_Button(int button, bool down);
bool UIDev_Mouse_Wheel(float delta);
bool UIDev_Key(WPARAM virtualkey, bool down);
bool UIDev_Character(wchar_t unit);
void UIDev_Focus(bool focused);
bool UIDev_Wants_Mouse(void);
