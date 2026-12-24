/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/* $Header: /CounterStrike/CARGO.CPP 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : CARGO.CPP                                                    *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : April 23, 1994                                               *
 *                                                                                             *
 *                  Last Update : 10/31/94 [JLB]                                               *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   CargoClass::Attach -- Add unit to cargo hold.                                             *
 *   CargoClass::Attached_Object -- Determine attached unit pointer.                           *
 *   CargoClass::Debug_Dump -- Displays the cargo value to the monochrome screen.              *
 *   CargoClass::Detach_Object -- Removes a unit from the cargo hold.                          *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "cargo.h"

#include "foot.h"
#include "mono.h"

#include <algorithm>

// ----------------------------------------------------------------
#ifdef _DEBUG
void CargoClass::Debug_Dump(MonoClass * mono) const
{
	if (!How_Many()) {
		return;
	}
	mono->Set_Cursor(63, 3);
	mono->Printf("(%d)%04X", How_Many(), Next_To_Unload());
}
#endif

// ----------------------------------------------------------------
// Takes one object aboard. Next is the cell occupier chain, so it is
// cleared and never followed.
void CargoClass::Attach(FootClass * object)
{
	if (!object) {
		return;
	}

	object->Limbo();
	object->Next = nullptr;
	Hold.push_front(object);
}

// ----------------------------------------------------------------
// Collects the leading chain of foot objects, matching the original:
// if the chain ends in a non-foot, only 'object' itself is taken.
static void Collect_Foot_Chain(FootClass * object, std::vector<FootClass *> & out)
{
	out.push_back(object);

	std::vector<FootClass *> chain;
	ObjectClass * o = object->Next;
	while (o && o->Is_Foot()) {
		chain.push_back(static_cast<FootClass *>(o));
		o = o->Next;
	}

	if (o) {
		return; // chain ended in a non-foot: original dropped the chain
	}
	out.insert(out.end(), chain.begin(), chain.end());
}

void CargoClass::Attach_Group(FootClass * object)
{
	if (!object) {
		return;
	}

	object->Limbo();

	std::vector<FootClass *> group; // group[0] is the old head
	Collect_Foot_Chain(object, group);

	for (FootClass * f : group) {
		f->Next = nullptr; // no longer a chain, the vector is the list
	}

	// Old code put group head on top of the existing hold, so push reversed.
	for (auto it = group.rbegin(); it != group.rend(); ++it) {
		Hold.push_back(*it);
	}
}

// ----------------------------------------------------------------
FootClass * CargoClass::Detach_Object()
{
	if (Hold.empty()) {
		return nullptr;
	}

	FootClass * unit = Hold.front();
	Hold.pop_front();
	unit->Next = nullptr;
	return unit;
}

// ----------------------------------------------------------------
void CargoClass::Detach(FootClass * object)
{
	if (!object) {
		return;
	}

	auto it = std::find(Hold.begin(), Hold.end(), object);
	if (it == Hold.end()) {
		return;
	}

	Hold.erase(it);
	object->Next = nullptr;
}

// ----------------------------------------------------------------
int CargoClass::Total_Size() const
{
	int size = 0;
	for (const FootClass * obj : Hold) {
		size += obj->TClass->Size;
	}
	return size;
}
