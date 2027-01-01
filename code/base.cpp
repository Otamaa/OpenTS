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

/* $Header: /CounterStrike/BASE.CPP 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : BASE.CPP                                                     *
 *                                                                                             *
 *                   Programmer : Bill Randolph                                                *
 *                                                                                             *
 *                   Start Date : 03/27/95                                                     *
 *                                                                                             *
 *                  Last Update : July 30, 1996 [JLB]                                          *
 *                                                                                             *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "base.h"

#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "overtype.h"
#include "savestream.h"

#include <algorithm>
#include <charconv>
#include <format>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>


char const * const BaseClass::INI_NAME = "Base";

namespace
{

// Like atoi: skips leading blanks, stops at the first other character and returns 0 if there is no number.
int To_Int(std::string_view text)
{
	text.remove_prefix(std::min(text.find_first_not_of(" \t"), text.size()));
	if (text.starts_with('+')) {
		text.remove_prefix(1);
	}

	int value = 0;
	std::from_chars(text.data(), text.data() + text.size(), value);
	return (value);
}

} // namespace


/***********************************************************************************************
 * BaseClass::Is_Built -- Tells if given item in the list has been built yet                   *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      index      index into base list                                                        *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      true = yes, false = no                                                                 *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *=============================================================================================*/
bool BaseClass::Is_Built(int index) const
{
	if (Get_Building(index) != nullptr) {
		return (true);
	}

	StructType build = Nodes[index].Type;
	if (build >= STRUCT_FIRST) {

		BuildingTypeClass const * btype = BuildingTypes[build];
		if (btype->IsWall) {

			CellClass & cellptr = Map[Nodes[index].CellID];
			if (cellptr.Overlay == btype->ToOverlay->HeapID) {
				return (true);
			}

			if (cellptr.Cell_Building() != NULL) {
				return (true);
			}
		}
	}

	return (false);
}


/***********************************************************************************************
 * BaseClass::Get_Building -- Returns ptr to the built building for the given node             *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      obj      pointer to building to test                                                   *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      ptr to already-built building, NULL if none                                            *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *   07/30/1996 JLB : Handle arbitrary overlapper list length.                                 *
 *=============================================================================================*/
BuildingClass * BaseClass::Get_Building(int index) const
{
	BaseNodeClass const & node = Nodes[index];
	if (!node.Has_Cell() || node.Type < STRUCT_FIRST) return (nullptr);

	/*
	**	Check the location on the map where this building should be; if it's
	**	there, return a pointer to it.
	*/
	BuildingTypeClass const * btype = BuildingTypes[node.Type];
	BuildingClass * bldg = Map[node.CellID].Cell_Building();

	if (bldg == nullptr || bldg->PositionCell != node.CellID || bldg->House != House) return (nullptr);
	if (bldg->Class == btype) return (bldg);
	if (btype->PowersUpBuilding.empty()) return (nullptr);

	/*
	**	An upgrade is built if the building carries more upgrades of this type than the
	**	nodes before this one account for.
	*/
	auto const claims_one = [&](BaseNodeClass const & earlier) {
		return (earlier.Type >= STRUCT_FIRST && BuildingTypes[earlier.Type] == btype && earlier.CellID == bldg->PositionCoord.As_Cell());
	};

	auto const carried = std::ranges::count(bldg->Upgrades, btype);
	auto const claimed = std::ranges::count_if(Nodes | std::views::take(index), claims_one);

	return (carried > claimed ? bldg : nullptr);
}


std::optional<int> BaseClass::Next_Buildable_Index(StructType type) const
{
	for (int index = 0; index < Node_Count(); index++) {
		if ((type == STRUCT_NONE || Nodes[index].Type == type) && !Is_Built(index)) {
			return (index);
		}
	}
	return (std::nullopt);
}


BaseNodeClass * BaseClass::Next_Buildable(StructType type)
{
	std::optional<int> const index = Next_Buildable_Index(type);
	return (index ? &Nodes[*index] : nullptr);
}


//void BaseClass::Insert_Node(int index, BaseNodeClass const & node)
//{
//	if (index >= 0 && index <= Node_Count()) {
//		Nodes.insert(Nodes.begin() + index, node);
//	}
//}
//
//
//void BaseClass::Remove_Node(int index)
//{
//	if (index >= 0 && index < Node_Count()) {
//		Nodes.erase(Nodes.begin() + index);
//	}
//}
//
//
//void BaseClass::Add_Inner_Cell(Cell const & cell)
//{
//	if (!std::ranges::contains(InnerCells, cell)) {
//		InnerCells.push_back(cell);
//	}
//}
//
//
//void BaseClass::Remove_Inner_Cell(Cell const & cell)
//{
//	if (auto const found = std::ranges::find(InnerCells, cell); found != InnerCells.end()) {
//		InnerCells.erase(found);
//	}
//}


/***********************************************************************************************
 * BaseClass::Read_INI -- INI reading routine                                                  *
 *                                                                                             *
 * INI entry format:                                                                           *
 *      BLDG=COORDINATE                                                                        *
 *      BLDG=COORDINATE                                                                        *
 *        ...                                                                                  *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      buffer      pointer to loaded INI file                                                 *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      none.                                                                                  *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      This routines assumes there is only one base defined for the scenario.                 *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/24/1995 BRR : Created.                                                                 *
 *   02/20/1996 JLB : Fixed to know what house to build base from.                             *
 *=============================================================================================*/
void BaseClass::Read_INI(CCINIClass const & ini, char const * hname)
{
	PercentBuilt = ini.Get_Int(hname, "PercentBuilt", PercentBuilt);

	/*
	**	Read the number of buildings that will go into the base node list
	*/
	int const count = ini.Get_Int(hname, "NodeCount", 0);

	/*
	**	Read each entry in turn, in the same order they were written out. An entry is the
	**	building type (a name, or a negative number), then the cell's X and Y.
	*/
	for (int i = 0; i < count; i++) {
		std::string const key = std::format("{:03}", i);
		char buf[128] = {};
		ini.Get_String(hname, key.c_str(), "", buf, sizeof(buf));

		std::string_view fields[3];
		int found = 0;
		for (auto && part : std::string_view(buf) | std::views::split(',')) {
			std::string_view const field(part.begin(), part.end());
			if (field.empty()) continue;

			fields[found++] = field;
			if (found == 3) break;
		}

		if (found < 3) {
			DebugString("Base plan [%s]: skipping bad entry %s\n", hname, key.c_str());
			continue;
		}

		StructType const type = fields[0].starts_with('-') ? static_cast<StructType>(To_Int(fields[0])) : BuildingTypeClass::From_Name(std::string(fields[0]).c_str());

		Nodes.emplace_back(type, Cell(To_Int(fields[1]), To_Int(fields[2])));
	}
}


/***********************************************************************************************
 * BaseClass::Write_INI -- Writes all the base information to the INI database.                *
 *                                                                                             *
 *    Use this routine to write all prebuild base information to the INI database specified.   *
 *                                                                                             *
 * INPUT:   ini   -- Reference to the INI database to store the data to.                       *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   If there was any preexisting prebuild base data in the database, it will be     *
 *             be erased by this routine.                                                      *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/30/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void BaseClass::Write_INI(CCINIClass & ini, char const * hname) const
{
	ini.Put_Int(hname, "PercentBuilt", PercentBuilt);

	/*
	**	Save the # of buildings in the Nodes list.  This is essential because
	**	they must be read in the same order they were created, so "000" must be
	**	read first, etc.
	*/
	ini.Put_Int(hname, "NodeCount", Node_Count());

	for (auto const [index, node] : std::views::enumerate(Nodes)) {
		std::string const type = node.Type >= STRUCT_FIRST ? std::string(static_cast<char const *>(BuildingTypes[node.Type]->IniName)) : std::to_string(std::to_underlying(node.Type));

		std::string const key = std::format("{:03}", index);
		std::string const value = std::format("{},{},{}", type, node.CellID.X, node.CellID.Y);

		ini.Put_String(hname, key.c_str(), value.c_str());
	}
}

void BaseClass::Serialize(SaveStreamClass & stream)
{
	stream.Serialize(Nodes);
	stream.Serialize(PercentBuilt);
	stream.Serialize(InnerCells);
	stream.Serialize(OuterCells);
	stream.Serialize(PlacementCenter);
	stream.Serialize(BaseAreaRect);
	stream.Serialize(LastBaseAreaRect);
	stream.Serialize(House);
}


void BaseClass::Compute_CRC(CRCEngine & crc) const
{
	crc(Node_Count());
	for (BaseNodeClass const & node : Nodes) {
		crc(node.Type);
		crc(node.CellID.X);
		crc(node.CellID.Y);
	}

	for (std::vector<Cell> const * cells : {&InnerCells, &OuterCells}) {
		crc(static_cast<int>(cells->size()));
		for (Cell const & cell : *cells) {
			crc(cell.X);
			crc(cell.Y);
		}
	}
	crc(PlacementCenter.X);
	crc(PlacementCenter.Y);
	crc(BaseAreaRect.X);
	crc(BaseAreaRect.Y);
	crc(BaseAreaRect.Width);
	crc(BaseAreaRect.Height);
	crc(LastBaseAreaRect.X);
	crc(LastBaseAreaRect.Y);
	crc(LastBaseAreaRect.Width);
	crc(LastBaseAreaRect.Height);
	if (House != NULL) crc(House->Fetch_ID());
}
