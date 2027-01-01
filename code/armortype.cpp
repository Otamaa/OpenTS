/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "nameindex.h"

#include "armortype.h"

#include "ccini.h"
#include "classids.h"
#include "crc.h"
#include "dbgprint.h"
#include "findmake.h"
#include "globals.h"
#include "savestream.h"
#include "tracker.h"
#include "vector.h"

#include <algorithm>
#include <cassert>
#include <cctype>
#include <cstddef>
#include <cstring>
#include <type_traits>


/***************************************************************************
**	These are the text names for the various armor types a unit may possess.
*/
static char const * const ArmorName[ARMOR_COUNT] = {
	"none",
	"wood",
	"light",	// ARMOR_ALUMINUM
	"heavy",	// ARMOR_STEEL
	"concrete"
};

namespace {

std::string Lowercase(char const * text)
{
	std::string result(text);
	std::transform(result.begin(), result.end(), result.begin(),
		[](unsigned char character) { return((char)std::tolower(character)); });
	return(result);
}

}

std::unordered_map<std::string, int> ArmorTypeClass::ArmorLookup;
std::vector<ArmorTypeClass::ParserData> ArmorTypeClass::ArmorTagsLookup;


ArmorTypeClass::ArmorTypeClass(char const * ininame) :
	BASECLASS(ininame),
	Modifier(1.0),
	IsForceFire(true),
	IsPassiveAcquire(true),
	IsRetaliate(true),
	BaseArmor(ARMOR_INVALID)
{
	Create_ID();
	if (ininame != NULL) {
		std::string const lookup = Lowercase(ininame);
		ArmorLookup[lookup] = ArmorTypes.Count();
		ArmorTagsLookup.emplace_back(
			std::move(std::string("ForceFire.") + ininame),
			std::move(std::string("Retaliate.") + ininame),
			std::move(std::string("PassiveAcquire.") + ininame),
			std::move(std::string("Modifier.") + ininame)
		);
	}
	ArmorTypes.Add(this);
}


ArmorTypeClass::~ArmorTypeClass(void)
{
	Detach_This_From_All(this);
	int index = -1;
	for (int candidate = 0; candidate < ArmorTypes.Count(); candidate++) {
		if (ArmorTypes[candidate] == this) {
			index = candidate;
			break;
		}
	}
	if (index >= 0) {
		std::string const lookup = Lowercase(Name());
		auto found = ArmorLookup.find(lookup);
		if (found != ArmorLookup.end() && found->second == index) {
			ArmorLookup.erase(found);
		}
		if (index < (int)ArmorTagsLookup.size()) {
			ArmorTagsLookup.erase(ArmorTagsLookup.begin() + index);
		}
	}
	ArmorTypes.Delete(this);
}


/// <summary>
/// Call this before other armor types are created, because the first ones have fixed numbers.
/// </summary>
void ArmorTypeClass::Create_Builtin(void)
{
	assert(ArmorTypes.Count() == 0);

	// Find_Or_Make can't be used here, because it returns NULL for "none".
	for (char const * name : ArmorName) {
		new ArmorTypeClass(name);
	}
}


ArmorTypeClass * ArmorTypeClass::Find_Or_Make(char const * name)
{
	return(TFind_Or_Make<ArmorTypeClass>(name, ArmorTypes));
}


ArmorType ArmorTypeClass::From_Name(char const * name)
{
	static NameIndexClass index;
	int const found = index.Find(ArmorTypes, name);
	return(found < 0 ? ARMOR_INVALID : ArmorType(found));
}


bool ArmorTypeClass::Is_Based_On(ArmorTypeClass const * armor) const
{
	for (ArmorType base = BaseArmor; base != ARMOR_INVALID; base = ArmorTypes[base]->BaseArmor) {
		if (ArmorTypes[base] == armor) {
			return(true);
		}
	}
	return(false);
}


bool ArmorTypeClass::Read_INI(CCINIClass const & ini)
{
	if (!BASECLASS::Read_INI(ini)) {
		return(false);
	}

	std::string const modifier = ini.Get_String(Name(), "Modifier");
	if (!modifier.empty()) {
		Modifier = Parse_Percentage(modifier.c_str());
	}

	IsForceFire = ini.Get_Bool(Name(), "ForceFire", IsForceFire);
	IsPassiveAcquire = ini.Get_Bool(Name(), "PassiveAcquire", IsPassiveAcquire);
	IsRetaliate = ini.Get_Bool(Name(), "Retaliate", IsRetaliate);

	std::string const basename = ini.Get_String(Name(), "BaseArmor");
	if (!basename.empty()) {
		const auto it = ArmorLookup.find(Lowercase(basename.c_str()));

		if (it == ArmorLookup.end()) {
			return (true);
		} else if (it->second == ARMOR_INVALID) {
			DebugString("[%s] BaseArmor=%s is not an armor; ignored.\n", Name(), basename.c_str());
		} else if (ArmorTypes[it->second] == this || ArmorTypes[it->second]->Is_Based_On(this)) {
			DebugString("[%s] BaseArmor=%s would base the armor on itself; ignored.\n", Name(), basename.c_str());
		} else {
			BaseArmor = (ArmorType)it->second;
		}
	}

	return(true);
}


void ArmorTypeClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(Modifier);
	crc(IsForceFire);
	crc(IsPassiveAcquire);
	crc(IsRetaliate);
	crc((int)BaseArmor);
}


ClassID ArmorTypeClass::Class_ID(void) const
{
	return(ClassID_ArmorTypeClass);
}


void ArmorTypeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Modifier);
	stream.Serialize(IsForceFire);
	stream.Serialize(IsPassiveAcquire);
	stream.Serialize(IsRetaliate);
	stream.Serialize(BaseArmor);
	if (stream.Is_Loading()) {
		Register();
	}
}


template<typename T>
static std::optional<T> Parse_Value(char const * text)
{
	if constexpr (std::is_same_v<T, bool>) {
		return(Parse_Boolean(text));
	} else {
		return(Parse_Percentage(text));
	}
}


template<typename T, T ArmorTypeClass::* DEFAULT, ArmorTypeClass::ParserData::LookFor look>
void ArmorValues<T, DEFAULT, look>::Set(ArmorType armor, T value)
{
	if (std::size_t(armor) >= Values.size()) {
		Values.resize(std::size_t(armor) + 1);
	}
	Values[armor] = value;
}


template<typename T, T ArmorTypeClass::* DEFAULT, ArmorTypeClass::ParserData::LookFor look>
void ArmorValues<T, DEFAULT, look>::Read_List(std::string text)
{
	char const * token = strtok(text.data(), ",");
	for (int index = 0; index < ArmorTypes.Count() && token != NULL; index++) {
		std::optional<T> const value = Parse_Value<T>(token);
		if (value) {
			Set(ArmorType(index), *value);
		}
		token = strtok(NULL, ",");
	}
}



template<typename T, T ArmorTypeClass::* DEFAULT, ArmorTypeClass::ParserData::LookFor look>
void ArmorValues<T, DEFAULT, look>::Read_Keys(CCINIClass const & ini, char const * section, char const * key)
{
	for (int index = 0; index < ArmorTypes.Count(); index++) {
		auto entry = ArmorTypeClass::ArmorTagsLookup[index].WhichTag(look);
		std::string const text = ini.Get_String(section, entry.c_str());
		if (text.empty()) {
			continue;
		}
		std::optional<T> const value = Parse_Value<T>(text.c_str());
		if (value) {
			Set(ArmorType(index), *value);
		}
	}
}


template<typename T, T ArmorTypeClass::* DEFAULT, ArmorTypeClass::ParserData::LookFor look>
T ArmorValues<T, DEFAULT, look>::Against(ArmorType armor) const
{
	for (;;) {
		if (std::size_t(armor) < Values.size() && Values[armor]) {
			return(*Values[armor]);
		}
		ArmorTypeClass const * type = ArmorTypes[armor];
		if (type->BaseArmor == ARMOR_INVALID) {
			return(type->*DEFAULT);
		}
		armor = type->BaseArmor;
	}
}


template class ArmorValues<double, &ArmorTypeClass::Modifier, ArmorTypeClass::ParserData::LookFor::Modifier>;
template class ArmorValues<bool, &ArmorTypeClass::IsForceFire, ArmorTypeClass::ParserData::LookFor::IsForceFire>;
template class ArmorValues<bool, &ArmorTypeClass::IsPassiveAcquire, ArmorTypeClass::ParserData::LookFor::IsPassiveAcquire>;
template class ArmorValues<bool, &ArmorTypeClass::IsRetaliate, ArmorTypeClass::ParserData::LookFor::IsRetaliate>;

void ArmorTypeClass::Register(void)
{
	char const * name = Name();
	if (name == NULL || *name == '\0') {
		return;
	}
	int index = -1;
	for (int candidate = 0; candidate < ArmorTypes.Count(); candidate++) {
		if (ArmorTypes[candidate] == this) {
			index = candidate;
			break;
		}
	}
	if (index < 0) {
		return;
	}
	ArmorLookup[Lowercase(name)] = index;
	while ((int)ArmorTagsLookup.size() <= index) {
		ArmorTagsLookup.emplace_back();
	}
	ArmorTagsLookup[index] = ParserData {
		std::string("ForceFire.") + name,
		std::string("Retaliate.") + name,
		std::string("PassiveAcquire.") + name,
		std::string("Modifier.") + name
	};
}
