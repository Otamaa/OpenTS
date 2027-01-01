/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 ra2-decomp contributors
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The file format and load rules follow StringTable in https://github.com/gibbo101/ra2-decomp
// and CSFLoader in https://github.com/Otamaa/Phobos-Minimal.

#include "always.h"

#include "stringtable.h"

#include "utf8.h"

#include <algorithm>
#include <utility>


// Reads the fields of a table in order, refusing any that runs past the end of the file.
class CSFReaderClass
{
	public:
		explicit CSFReaderClass(std::span<std::byte const> data) : Data(data) {}

		bool Is_Finished(void) const {return(Data.empty());}

		bool Read(std::uint32_t & value)
		{
			std::span<std::byte const> bytes;
			if (!Read(4, bytes)) {
				return(false);
			}

			value = 0;
			for (int index = 3; index >= 0; index--) {
				value = (value << 8) | std::to_integer<std::uint32_t>(bytes[index]);
			}
			return(true);
		}

		bool Read(std::size_t count, std::span<std::byte const> & bytes)
		{
			if (count > Data.size()) {
				return(false);
			}

			bytes = Data.first(count);
			Data = Data.subspan(count);
			return(true);
		}

		// A string stored as its length in bytes and then the bytes.
		bool Read(std::string & text)
		{
			std::uint32_t length = 0;
			std::span<std::byte const> bytes;
			if (!Read(length) || !Read(length, bytes)) {
				return(false);
			}

			text.assign(reinterpret_cast<char const *>(bytes.data()), bytes.size());
			return(true);
		}

	private:
		std::span<std::byte const> Data;
};


// A value is UTF-16LE with every bit inverted.
static std::u16string Decode_Value(std::span<std::byte const> bytes)
{
	std::u16string text;
	text.reserve(bytes.size() / 2);

	for (std::size_t index = 0; index + 1 < bytes.size(); index += 2) {
		unsigned const unit = std::to_integer<unsigned>(bytes[index]) | (std::to_integer<unsigned>(bytes[index + 1]) << 8);
		char16_t const code = static_cast<char16_t>(~unit);
		if (code == u'\0') {
			break;
		}
		text.push_back(code);
	}
	return(text);
}


// Drops repeated spaces and the spaces at either end of each line, as the game does.
static std::u16string Trim_Spaces(std::u16string_view text)
{
	std::u16string result;
	result.reserve(text.size());

	bool line_start = true;
	for (char16_t const code : text) {
		if (code == u' ') {
			if (line_start || (!result.empty() && result.back() == u' ')) {
				continue;
			}
		} else if (code == u'\n' || code == u'\t') {
			if (!result.empty() && result.back() == u' ') {
				result.pop_back();
			}
			result.push_back(code);
			line_start = true;
			continue;
		}

		result.push_back(code);
		line_start = false;
	}

	if (!result.empty() && result.back() == u' ') {
		result.pop_back();
	}
	return(result);
}


static std::string To_UTF8(std::u16string_view text)
{
	std::string result;
	result.reserve(text.size());

	for (std::size_t index = 0; index < text.size(); index++) {
		char32_t code = text[index];

		bool const high = code >= 0xD800 && code <= 0xDBFF;
		if (high && index + 1 < text.size() && text[index + 1] >= 0xDC00 && text[index + 1] <= 0xDFFF) {
			code = 0x10000 + ((code - 0xD800) << 10) + (text[index + 1] - 0xDC00);
			index++;
		} else if (code >= 0xD800 && code <= 0xDFFF) {
			code = UTF8::REPLACEMENT;
		}

		char sequence[UTF8::MAX_SEQUENCE];
		result.append(sequence, UTF8::Encode(code, sequence));
	}

	if (result.size() > StringTableClass::MAX_TEXT) {
		result.resize(UTF8::Boundary_Before(result.c_str(), StringTableClass::MAX_TEXT));
	}
	return(result);
}


std::string StringTableClass::Key(std::string_view label)
{
	std::string key(label);
	for (char & letter : key) {
		if (letter >= 'A' && letter <= 'Z') {
			letter = static_cast<char>(letter - 'A' + 'a');
		}
	}
	return(key);
}


/// <summary>
/// Adds the labels of a CSF file, replacing any already held.
/// </summary>
/// <returns>bool; Was the file taken? A file that is damaged or in the wrong language changes
/// nothing.</returns>
bool StringTableClass::Load(std::span<std::byte const> file, CSFRole role)
{
	CSFReaderClass reader(file);

	std::uint32_t signature = 0;
	std::uint32_t version = 0;
	std::uint32_t labelcount = 0;
	std::uint32_t valuecount = 0;
	std::uint32_t unused = 0;
	std::uint32_t language_field = 0;

	if (!reader.Read(signature) || signature != CSF_SIGNATURE
			|| !reader.Read(version) || !reader.Read(labelcount) || !reader.Read(valuecount)
			|| !reader.Read(unused) || !reader.Read(language_field)) {
		return(false);
	}

	// A table older than version 2 has no language and counts as US.
	CSFLanguage const language = version < 2 ? CSFLanguage::US : static_cast<CSFLanguage>(language_field);

	if (role == CSFRole::SAME_LANGUAGE) {
		if (version < 2 || (Language && language != *Language && language != CSFLanguage::ANY)) {
			return(false);
		}
	}

	std::vector<std::pair<std::string, EntryType>> labels;

	while (!reader.Is_Finished()) {
		std::uint32_t id = 0;
		std::uint32_t values = 0;
		std::string name;
		if (!reader.Read(id) || id != CSF_LABEL_SIGNATURE || !reader.Read(values) || !reader.Read(name)) {
			return(false);
		}

		// Only the first value of a label is used.
		for (std::uint32_t index = 0; index < values; index++) {
			std::uint32_t length = 0;
			std::span<std::byte const> bytes;
			if (!reader.Read(id) || (id != CSF_VALUE_SIGNATURE && id != CSF_EXVALUE_SIGNATURE)
					|| !reader.Read(length) || length > file.size() / 2 || !reader.Read(length * 2, bytes)) {
				return(false);
			}

			std::string speech;
			if (id == CSF_EXVALUE_SIGNATURE && !reader.Read(speech)) {
				return(false);
			}

			if (index == 0) {
				labels.emplace_back(Key(name), EntryType{name, To_UTF8(Trim_Spaces(Decode_Value(bytes))), std::move(speech)});
			}
		}
	}

	for (auto & [key, entry] : labels) {
		Entries.insert_or_assign(std::move(key), std::move(entry));
	}

	bool const sets_language = role == CSFRole::BASE || (role == CSFRole::SAME_LANGUAGE && !Language);
	if (sets_language && language != CSFLanguage::ANY) {
		Language = language;
	}
	return(true);
}


void StringTableClass::Clear(void)
{
	Entries.clear();
	Generated.clear();
	Language.reset();
}


/// <summary>
/// The text of a label.
/// </summary>
/// <returns>The text, or NULL when no table holds the label.</returns>
char const * StringTableClass::Find(std::string_view label) const
{
	auto const found = Entries.find(Key(label));
	return(found != Entries.end() ? found->second.Text.c_str() : nullptr);
}


/// <summary>
/// The speech name a label carries.
/// </summary>
/// <returns>The name, or NULL when the label has none.</returns>
char const * StringTableClass::Speech(std::string_view label) const
{
	auto const found = Entries.find(Key(label));
	if (found == Entries.end() || found->second.Speech.empty()) {
		return(nullptr);
	}
	return(found->second.Speech.c_str());
}


/// <summary>
/// The text to show for a label. "NOSTR:text" gives the text after the colon, and a label no
/// table holds gives "MISSING:'label'".
/// </summary>
char const * StringTableClass::Fetch(std::string_view label)
{
	static constexpr std::string_view NOSTR = "NOSTR:";

	bool const literal = label.starts_with(NOSTR);
	if (!literal) {
		char const * const text = Find(label);
		if (text != nullptr) {
			return(text);
		}
	}

	auto [found, added] = Generated.try_emplace(std::string(label));
	if (added) {
		if (literal) {
			found->second = label.substr(NOSTR.size());
		} else {
			found->second = "MISSING:'" + found->first + "'";
		}
	}
	return(found->second.c_str());
}


std::vector<StringTableClass::LabelType> StringTableClass::Labels(void) const
{
	std::vector<std::pair<std::string_view, EntryType const *>> sorted;
	sorted.reserve(Entries.size());
	for (auto const & [key, entry] : Entries) {
		sorted.emplace_back(key, &entry);
	}
	std::ranges::sort(sorted, {}, [](auto const & item) { return(item.first); });

	std::vector<LabelType> labels;
	labels.reserve(sorted.size());
	for (auto const & [key, entry] : sorted) {
		labels.push_back({entry->Name.c_str(), entry->Text.c_str(), entry->Speech.c_str()});
	}
	return(labels);
}


// The letter that names the files of the current language, as in opents_g.csf.
char const * StringTableClass::Language_Letter(void) const
{
	switch (Language.value_or(CSFLanguage::US)) {
		case CSFLanguage::US:
		case CSFLanguage::UK:
		case CSFLanguage::JABBERWOCKIE:	return("e");
		case CSFLanguage::GERMAN:		return("g");
		case CSFLanguage::FRENCH:		return("f");
		case CSFLanguage::SPANISH:		return("s");
		case CSFLanguage::ITALIAN:		return("i");
		case CSFLanguage::JAPANESE:		return("j");
		case CSFLanguage::KOREAN:		return("k");
		case CSFLanguage::CHINESE:		return("c");
		default:						return("us");
	}
}
