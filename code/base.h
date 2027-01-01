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

/* $Header: /CounterStrike/BASE.H 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : BASE.H                                                       *
 *                                                                                             *
 *                   Programmer : Bill Randolph                                                *
 *                                                                                             *
 *                   Start Date : 03/27/95                                                     *
 *                                                                                             *
 *                  Last Update : March 27, 1995                                               *
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "coord.h"
#include "rect.h"

#include "house.hh"
#include "struct.hh"

#include <optional>
#include <vector>


class CCINIClass;
class CRCEngine;
class BuildingClass;
class HouseClass;
class SaveStreamClass;

/****************************************************************************
**	This class defines one "node" in the pre-built base list.  Each node
**	contains a type of building to build, and the COORDINATE to build it at.
*/
class BaseNodeClass
{
	public:
		BaseNodeClass(void) = default;
		BaseNodeClass(StructType building, Cell cell) : Type(building), CellID(cell) {}
		~BaseNodeClass() = default;

		bool operator==(BaseNodeClass & node) { return (Type == node.Type && CellID == node.CellID); }
		bool operator==(BaseNodeClass const & node) { return (Type == node.Type && CellID == node.CellID); }
		bool operator!=(BaseNodeClass const & node) { return (!(*this == node)); }
		bool operator>(BaseNodeClass const &) { return (true); }

		StructType Type = STRUCT_NONE;

		// Cell(0, 0) if the building has no position yet.
		Cell CellID;

		[[nodiscard]] bool Has_Cell(void) const { return (CellID != Cell(0, 0)); }

		template<typename S>
		void Serialize(S & stream)
		{
			stream.Serialize(Type);
			stream.Serialize(CellID);
		}
};


/****************************************************************************
**	This is the class that defines a pre-built base for the computer AI.
** (Despite its name, this is NOT the "base" class for C&C's class hierarchy!)
*/
class BaseClass
{
	public:
		BaseClass(void) = default;
		~BaseClass(void) = default;

		void Init(void) { Nodes.clear(); }

		/*
		**	The standard suite of load/save support routines
		*/
		void Read_INI(CCINIClass const & ini, char const * hname);
		void Write_INI(CCINIClass & ini, char const * hname) const;
		void Serialize(SaveStreamClass & stream);
		virtual void Compute_CRC(CRCEngine &) const;

		/*
		**	Queries about the nodes. The index must be in range.
		*/
		[[nodiscard]] bool Is_Built(int index) const;
		[[nodiscard]] BuildingClass * Get_Building(int index) const;

		// The first node that still has to be built, of the given type or of any type.
		[[nodiscard]] std::optional<int> Next_Buildable_Index(StructType type = STRUCT_NONE) const;

		// The same, as a pointer (nullptr if none). Adding or removing nodes invalidates it.
		[[nodiscard]] BaseNodeClass * Next_Buildable(StructType type = STRUCT_NONE);

		/*
		**	Changes to the node list. An index that is out of range is ignored.
		*/
		[[nodiscard]] int Node_Count(void) const { return (static_cast<int>(Nodes.size())); }
		//[[nodiscard]] int Index_Of(BaseNodeClass const * node) const { return (static_cast<int>(node - Nodes.data())); }
		//void Insert_Node(int index, BaseNodeClass const & node);
		//void Remove_Node(int index);

		// InnerCells holds each cell once. Removing a cell that isn't listed does nothing.
		//void Add_Inner_Cell(Cell const & cell);
		//void Remove_Inner_Cell(Cell const & cell);

		/*
		**	This is the list of "nodes" that define the base.  Portions of this
		**	list can be pre-built by simply saving those buildings in the INI
		**	along with non-base buildings, so Is_Built will return true for them.
		*/
		std::vector<BaseNodeClass> Nodes;

		int PercentBuilt = 0;

		// Despite the name, these are the cells at the edge of the base area. New buildings are
		// placed there.
		std::vector<Cell> InnerCells;
		// Positions of the walls in the base plan. If there are any, the AI places its base
		// defenses there.
		std::vector<Cell> OuterCells;

		Cell PlacementCenter {0, 0};

		Rect BaseAreaRect {0, 0, 0, 0};

		// BaseAreaRect with a border of one cell, where the walls are planned.
		Rect LastBaseAreaRect {0, 0, 0, 0};

		/*
		**	This is the house this base belongs to.
		*/
		HouseClass * House = nullptr;

		static char const * const INI_NAME;
};
