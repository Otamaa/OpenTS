/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 ra2-decomp contributors
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "csf.hh"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>


/*
 * The game's localized text, keyed by label, read from CSF string tables. Labels match
 * without regard to case and a later table replaces the labels it repeats. Text is UTF-8.
 *
 * A pointer returned for a label stays valid until the next Load or Clear.
 */
class StringTableClass
{
	public:
		// One label as a table holds it, with the case of the file.
		struct LabelType
		{
			char const * Name;
			char const * Text;
			char const * Speech;	// Empty when the label has none.
		};

		// The longest text kept, in bytes. It matches the buffer Language.dll text is read into.
		static constexpr std::size_t MAX_TEXT = 2047;

		bool Load(std::span<std::byte const> file, CSFRole role);
		void Clear(void);

		bool Is_Empty(void) const {return(Entries.empty());}

		char const * Find(std::string_view label) const;
		char const * Speech(std::string_view label) const;
		char const * Fetch(std::string_view label);

		char const * Language_Letter(void) const;
		std::optional<CSFLanguage> Get_Language(void) const {return(Language);}

		std::vector<LabelType> Labels(void) const;

	private:
		struct EntryType
		{
			std::string Name;
			std::string Text;
			std::string Speech;
		};

		static std::string Key(std::string_view label);

		std::unordered_map<std::string, EntryType> Entries;

		// Text made up for labels no table holds, kept so that its pointer stays valid.
		std::unordered_map<std::string, std::string> Generated;

		std::optional<CSFLanguage> Language;
};
