/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// These targets compile blit.cpp on their own. Nothing is ever captured in them.

#include "staticcompare.h"


bool Static_Compare_Capturing(void)
{
	return(false);
}


void Static_Compare_Row_Before(void const *, bool, int, int, int, short const *,
							   unsigned short const *, unsigned short *, unsigned short *)
{
}


void Static_Compare_Row_After(unsigned short const *, unsigned short *)
{
}
