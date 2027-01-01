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

/* $Header: /CounterStrike/CARGO.H 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : CARGO.H                                                      *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : April 23, 1994                                               *
 *                                                                                             *
 *                  Last Update : April 23, 1994   [JLB]                                       *
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "rtti.hh"

#include <deque>


class FootClass;
class MonoClass;

/****************************************************************************
**	This class handles the basic cargo logic.
*/
class CargoClass
{
		friend class TechnoClass;

	public:
		/*---------------------------------------------------------------------
		**	Constructors, Destructors, and overloaded operators.
		*/
		CargoClass(void) {};
		~CargoClass(void) {};

		/*---------------------------------------------------------------------
		**	Member function prototypes.
		*/

#ifdef _DEBUG
		void Debug_Dump(MonoClass * mono) const;
#endif
		void AI(void) {};

		int How_Many(void) const { return ((int)CargoHold.size()); };
		int Total_Size(void) const;
		bool Is_Something_Attached(void) const { return (!CargoHold.empty()); };
		bool Is_Something_Attached(RTTIType rtti) const { return (Attached_Object(rtti) != 0); };
		FootClass * Attached_Object(void) const;
		FootClass * Attached_Object(RTTIType rtti) const;
		FootClass * Detach_Object(void);

		const auto & Passengers() const { return CargoHold; }

		void Detach(FootClass * object);
		void Attach(FootClass * object);
		void Attach_Group(FootClass * object);

		template<typename S>
		void Serialize(S & stream)
		{
			stream.Serialize(CargoHold);
		}

	private:
		/*
		**	The attached objects, with the most recently attached at the front. Other code walks
		**	the cargo through ObjectClass::Next, so every change here must keep each object's Next
		**	pointing at the object behind it (NULL for the last one).
		*/
		std::deque<FootClass *> CargoHold;
};
