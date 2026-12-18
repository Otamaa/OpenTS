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
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include <deque>

class FootClass;
class MonoClass;

class CargoClass
{
		friend class TechnoClass;

	public:
		CargoClass() = default;
		~CargoClass() = default;

#ifdef _DEBUG
		void Debug_Dump(MonoClass * mono) const;
#endif
		void AI() {}

		int How_Many() const { return static_cast<int>(Hold.size()); }
		int Total_Size() const;
		bool Is_Something_Attached() const { return !Hold.empty(); }

		FootClass * Next_To_Unload() const { return Hold.empty() ? nullptr : Hold.back(); }
		const auto& Passengers() const { return Hold; }

		FootClass * Detach_Object();
		void Detach(FootClass * object);
		void Attach(FootClass * object);
		void Attach_Group(FootClass * object);

		template<typename S>
		void Serialize(S & stream)
		{
			// Assumes stream can (de)serialize a size and a pointer/ID.
			unsigned count = static_cast<unsigned>(Hold.size());
			stream.Serialize(count);
			Hold.resize(count, nullptr);
			for (FootClass *& obj : Hold) {
				stream.Serialize(obj);
			}
		}

	private:
		std::deque<FootClass *> Hold; // back() == old CargoHold (head of list)
};
