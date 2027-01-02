/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once


// Who gets a master's slaves when the master is lost. SlaveFreedTo= in the INI.
enum class SlaveFreeType : int
{
	KILLER,		// The destroyer's house, or neutral when nobody destroyed the master.
	OWNER,		// The house the slaves were first made for.
	NEUTRAL,
};
