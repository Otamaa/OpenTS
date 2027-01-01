/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the CSF string table contract with no engine and no game data: how a file is read,
// which file wins, what a damaged file does and what an unknown label shows.

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "stringtable.h"

#include "doctest/doctest.h"


// Builds a CSF file in memory.
struct CSFBuilder
{
	std::vector<std::byte> Data;

	CSFBuilder(CSFLanguage language = CSFLanguage::US, std::uint32_t version = 3)
	{
		Number(CSF_SIGNATURE);
		Number(version);
		Number(0);
		Number(0);
		Number(0);
		Number(static_cast<std::uint32_t>(language));
	}

	void Number(std::uint32_t value)
	{
		for (int index = 0; index < 4; index++) {
			Data.push_back(static_cast<std::byte>((value >> (index * 8)) & 0xFF));
		}
	}

	void Narrow(std::string const & text)
	{
		Number(static_cast<std::uint32_t>(text.size()));
		for (char letter : text) {
			Data.push_back(static_cast<std::byte>(letter));
		}
	}

	CSFBuilder & Label(std::string const & name, std::u16string const & text, char const * speech = nullptr)
	{
		Number(CSF_LABEL_SIGNATURE);
		Number(1);
		Narrow(name);
		Number(speech != nullptr ? CSF_EXVALUE_SIGNATURE : CSF_VALUE_SIGNATURE);
		Number(static_cast<std::uint32_t>(text.size()));
		for (char16_t code : text) {
			std::uint16_t const inverted = static_cast<std::uint16_t>(~code);
			Data.push_back(static_cast<std::byte>(inverted & 0xFF));
			Data.push_back(static_cast<std::byte>(inverted >> 8));
		}
		if (speech != nullptr) {
			Narrow(speech);
		}
		return(*this);
	}
};


static std::string Text(StringTableClass const & table, char const * label)
{
	char const * const text = table.Find(label);
	return(text != nullptr ? text : "<none>");
}


TEST_CASE("a value is decoded to UTF-8 and found without regard to case")
{
	StringTableClass table;
	REQUIRE(table.Load(CSFBuilder().Label("GUI:Ok", u"Caf\u00E9 \U0001F600", "speech1").Data, CSFRole::BASE));

	CHECK(Text(table, "gui:ok") == "Caf\xC3\xA9 \xF0\x9F\x98\x80");
	CHECK(std::string(table.Speech("GUI:OK")) == "speech1");
}


TEST_CASE("spaces are trimmed as the game trims them")
{
	StringTableClass table;
	REQUIRE(table.Load(CSFBuilder().Label("A", u"  one   two  \n  three  ").Data, CSFRole::BASE));

	CHECK(Text(table, "A") == "one two\nthree");
}


TEST_CASE("a later file replaces labels and adds new ones")
{
	StringTableClass table;
	REQUIRE(table.Load(CSFBuilder().Label("A", u"base").Label("B", u"kept").Data, CSFRole::BASE));
	REQUIRE(table.Load(CSFBuilder().Label("a", u"mod").Label("C", u"new").Data, CSFRole::SAME_LANGUAGE));

	CHECK(Text(table, "A") == "mod");
	CHECK(Text(table, "B") == "kept");
	CHECK(Text(table, "C") == "new");
}


TEST_CASE("an added file must match the language unless it is marked for all")
{
	StringTableClass table;
	REQUIRE(table.Load(CSFBuilder(CSFLanguage::GERMAN).Label("A", u"de").Data, CSFRole::BASE));
	CHECK(std::string(table.Language_Letter()) == "g");

	CHECK_FALSE(table.Load(CSFBuilder(CSFLanguage::FRENCH).Label("A", u"fr").Data, CSFRole::SAME_LANGUAGE));
	CHECK(Text(table, "A") == "de");

	CHECK(table.Load(CSFBuilder(CSFLanguage::ANY).Label("B", u"all").Data, CSFRole::SAME_LANGUAGE));
	CHECK(table.Load(CSFBuilder(CSFLanguage::FRENCH).Label("C", u"fr").Data, CSFRole::ANY_LANGUAGE));
}


TEST_CASE("with no base table the first language file sets the language")
{
	StringTableClass table;
	REQUIRE(table.Load(CSFBuilder(CSFLanguage::FRENCH).Label("A", u"fr").Data, CSFRole::SAME_LANGUAGE));
	CHECK_FALSE(table.Load(CSFBuilder(CSFLanguage::GERMAN).Label("A", u"de").Data, CSFRole::SAME_LANGUAGE));
}


TEST_CASE("a damaged file changes nothing")
{
	StringTableClass table;
	REQUIRE(table.Load(CSFBuilder().Label("A", u"base").Data, CSFRole::BASE));

	std::vector<std::byte> const whole = CSFBuilder().Label("A", u"changed").Label("B", u"two", "s").Data;
	std::size_t const first_label_end = CSFBuilder().Label("A", u"changed").Data.size();

	for (std::size_t size = 0; size < whole.size(); size++) {
		if (size == 24 || size == first_label_end) {
			continue;		// A file may end after the header or after any whole label.
		}
		std::vector<std::byte> const cut(whole.begin(), whole.begin() + size);
		CHECK_FALSE(table.Load(cut, CSFRole::SAME_LANGUAGE));
		CHECK(Text(table, "A") == "base");
	}

	std::vector<std::byte> huge = whole;
	for (std::size_t index = 0; index < 4; index++) {
		huge[24 + 4 + 4 + 4 + 1 + 4 + index] = std::byte{0xFF};		// The value length.
	}
	CHECK_FALSE(table.Load(huge, CSFRole::SAME_LANGUAGE));
}


TEST_CASE("unknown labels and NOSTR text keep their pointers")
{
	StringTableClass table;

	char const * const missing = table.Fetch("Name:Gone");
	char const * const literal = table.Fetch("NOSTR:Plain text");
	for (int index = 0; index < 100; index++) {
		table.Fetch("filler" + std::to_string(index));
	}

	CHECK(std::string(missing) == "MISSING:'Name:Gone'");
	CHECK(std::string(literal) == "Plain text");
	CHECK(table.Fetch("Name:Gone") == missing);
}


TEST_CASE("long text is cut between characters")
{
	StringTableClass table;
	REQUIRE(table.Load(CSFBuilder().Label("A", std::u16string(1500, u'\u00E9')).Data, CSFRole::BASE));

	CHECK(std::strlen(table.Find("A")) == 2046);
}


TEST_CASE("labels are listed by name with the case and text of the last file")
{
	StringTableClass table;
	REQUIRE(table.Load(CSFBuilder().Label("Name:b", u"two").Label("NAME:A", u"one", "speech1").Data, CSFRole::BASE));
	REQUIRE(table.Load(CSFBuilder().Label("NAME:B", u"again").Data, CSFRole::SAME_LANGUAGE));

	std::vector<StringTableClass::LabelType> const labels = table.Labels();
	REQUIRE(labels.size() == 2);
	CHECK(std::string(labels[0].Name) == "NAME:A");
	CHECK(std::string(labels[0].Text) == "one");
	CHECK(std::string(labels[0].Speech) == "speech1");
	CHECK(std::string(labels[1].Name) == "NAME:B");
	CHECK(std::string(labels[1].Text) == "again");
	CHECK(std::string(labels[1].Speech).empty());
	CHECK(table.Get_Language() == CSFLanguage::US);
}
