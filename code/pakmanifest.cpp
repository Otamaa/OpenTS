/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Native .otspak archive support.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#include "pakmanifest.h"

#include <cstddef>
#include <cstring>
#include <map>


//----------------------------------------------------------------------------
// A strict JSON reader that keeps only the string members of the outer object.
//----------------------------------------------------------------------------
class JsonReaderClass
{
	public:
		explicit JsonReaderClass(std::string const & text) : Text(text) {}

		bool Read_Document(std::map<std::string, std::string> & members);

	private:
		static constexpr int MAX_DEPTH = 32;

		bool Read_Object(int depth, std::map<std::string, std::string> * members);
		bool Read_Array(int depth);
		bool Read_Value(int depth, std::string * string);
		bool Read_String(std::string & out);
		bool Read_Escape(std::string & out);
		bool Read_Hex(unsigned int & code);
		bool Read_Number(void);
		bool Read_Word(char const * word);
		int Read_Digits(void);

		void Skip_Space(void);
		bool Take(char wanted);
		char Peek(void) const {return(At < Text.size() ? Text[At] : '\0');}

		std::string const & Text;
		std::size_t At = 0;
};


bool JsonReaderClass::Read_Document(std::map<std::string, std::string> & members)
{
	// Some Windows editors start a UTF-8 file with a byte order mark.
	if (Text.starts_with("\xEF\xBB\xBF")) {
		At = 3;
	}

	Skip_Space();
	if (!Read_Object(0, &members)) {
		return(false);
	}
	Skip_Space();
	return(At == Text.size());
}


bool JsonReaderClass::Read_Object(int depth, std::map<std::string, std::string> * members)
{
	if (depth > MAX_DEPTH || !Take('{')) {
		return(false);
	}

	Skip_Space();
	if (Take('}')) {
		return(true);
	}

	for (;;) {
		std::string key;
		std::string value;
		Skip_Space();
		if (!Read_String(key)) {
			return(false);
		}
		Skip_Space();
		if (!Take(':')) {
			return(false);
		}
		Skip_Space();

		// One level of nesting is kept, as "outer/inner".
		if (members != nullptr && depth == 0 && Peek() == '{') {
			std::map<std::string, std::string> inner;
			if (!Read_Object(depth + 1, &inner)) {
				return(false);
			}
			for (auto const & [name, text] : inner) {
				(*members)[key + "/" + name] = text;
			}
		} else {
			bool const is_string = Peek() == '"';
			if (!Read_Value(depth, &value)) {
				return(false);
			}
			if (members != nullptr && is_string) {
				(*members)[key] = value;
			}
		}

		Skip_Space();
		if (Take('}')) {
			return(true);
		}
		if (!Take(',')) {
			return(false);
		}
	}
}


bool JsonReaderClass::Read_Array(int depth)
{
	if (depth > MAX_DEPTH || !Take('[')) {
		return(false);
	}

	Skip_Space();
	if (Take(']')) {
		return(true);
	}

	for (;;) {
		Skip_Space();
		if (!Read_Value(depth, nullptr)) {
			return(false);
		}
		Skip_Space();
		if (Take(']')) {
			return(true);
		}
		if (!Take(',')) {
			return(false);
		}
	}
}


bool JsonReaderClass::Read_Value(int depth, std::string * string)
{
	switch (Peek()) {
		case '{':
			return(Read_Object(depth + 1, nullptr));
		case '[':
			return(Read_Array(depth + 1));
		case 't':
			return(Read_Word("true"));
		case 'f':
			return(Read_Word("false"));
		case 'n':
			return(Read_Word("null"));
		case '"': {
			std::string unused;
			return(Read_String(string != nullptr ? *string : unused));
		}
		default:
			return(Read_Number());
	}
}


bool JsonReaderClass::Read_String(std::string & out)
{
	if (!Take('"')) {
		return(false);
	}

	while (At < Text.size()) {
		char const letter = Text[At++];
		if (letter == '"') {
			return(true);
		}
		if (static_cast<unsigned char>(letter) < 0x20) {
			return(false);
		}
		if (letter != '\\') {
			out += letter;
			continue;
		}
		if (!Read_Escape(out)) {
			return(false);
		}
	}
	return(false);
}


// Code points are written as UTF-8. Surrogate halves become a question mark.
static void Append_Utf8(std::string & out, unsigned int code)
{
	if (code >= 0xD800 && code <= 0xDFFF) {
		out += '?';
		return;
	}
	if (code < 0x80) {
		out += static_cast<char>(code);
		return;
	}
	if (code < 0x800) {
		out += static_cast<char>(0xC0 | (code >> 6));
		out += static_cast<char>(0x80 | (code & 0x3F));
		return;
	}
	out += static_cast<char>(0xE0 | (code >> 12));
	out += static_cast<char>(0x80 | ((code >> 6) & 0x3F));
	out += static_cast<char>(0x80 | (code & 0x3F));
}


bool JsonReaderClass::Read_Escape(std::string & out)
{
	static char const * const names = "\"\\/bfnrt";
	static char const * const values = "\"\\/\b\f\n\r\t";

	char const letter = Peek();
	At++;

	if (letter == 'u') {
		unsigned int code = 0;
		if (!Read_Hex(code)) {
			return(false);
		}
		Append_Utf8(out, code);
		return(true);
	}

	char const * const found = (letter != '\0') ? std::strchr(names, letter) : nullptr;
	if (found == nullptr) {
		return(false);
	}
	out += values[found - names];
	return(true);
}


bool JsonReaderClass::Read_Hex(unsigned int & code)
{
	for (int digit = 0; digit < 4; digit++) {
		char const letter = Peek();
		At++;
		if (letter >= '0' && letter <= '9') {
			code = code * 16 + (letter - '0');
		} else if (letter >= 'a' && letter <= 'f') {
			code = code * 16 + (letter - 'a' + 10);
		} else if (letter >= 'A' && letter <= 'F') {
			code = code * 16 + (letter - 'A' + 10);
		} else {
			return(false);
		}
	}
	return(true);
}


int JsonReaderClass::Read_Digits(void)
{
	int count = 0;
	while (Peek() >= '0' && Peek() <= '9') {
		At++;
		count++;
	}
	return(count);
}


bool JsonReaderClass::Read_Number(void)
{
	Take('-');
	bool const leading_zero = Peek() == '0';
	int const whole = Read_Digits();
	if (whole == 0 || (leading_zero && whole > 1)) {
		return(false);
	}
	if (Take('.') && Read_Digits() == 0) {
		return(false);
	}
	if (!Take('e') && !Take('E')) {
		return(true);
	}
	if (!Take('+')) {
		Take('-');
	}
	return(Read_Digits() > 0);
}


bool JsonReaderClass::Read_Word(char const * word)
{
	std::size_t const length = std::strlen(word);
	if (Text.compare(At, length, word) != 0) {
		return(false);
	}
	At += length;
	return(true);
}


void JsonReaderClass::Skip_Space(void)
{
	while (Peek() == ' ' || Peek() == '\t' || Peek() == '\r' || Peek() == '\n') {
		At++;
	}
}


bool JsonReaderClass::Take(char wanted)
{
	if (Peek() != wanted) {
		return(false);
	}
	At++;
	return(true);
}


//----------------------------------------------------------------------------
// PakManifestStruct
//----------------------------------------------------------------------------
bool PakManifestStruct::Parse(std::string const & text, PakManifestStruct & manifest, std::string & reason)
{
	std::map<std::string, std::string> members;
	if (!JsonReaderClass(text).Read_Document(members)) {
		reason = "is not a valid JSON object";
		return(false);
	}

	auto const version = members.find("version");
	if (version == members.end() || version->second.empty()) {
		reason = "has no \"version\" string";
		return(false);
	}

	manifest.Version = version->second;
	return(true);
}


//----------------------------------------------------------------------------
// ArtOptionsStruct
//----------------------------------------------------------------------------
static std::string Upper(std::string text)
{
	for (char & letter : text) {
		if (letter >= 'a' && letter <= 'z') {
			letter = static_cast<char>(letter - 'a' + 'A');
		}
	}
	return(text);
}


static bool Read_Choice(std::string const & value, bool & keep, std::string & reason)
{
	if (value != "keep" && value != "discard") {
		reason = "has an alpha value that is not \"keep\" or \"discard\"";
		return(false);
	}
	keep = value == "keep";
	return(true);
}


bool ArtOptionsStruct::Keeps(std::string const & name) const
{
	auto const found = Files.find(Upper(name));
	return(found != Files.end() ? found->second : KeepAlpha);
}


bool ArtOptionsStruct::Parse(std::string const & text, ArtOptionsStruct & options, std::string & reason)
{
	std::map<std::string, std::string> members;
	if (!JsonReaderClass(text).Read_Document(members)) {
		reason = "is not a valid JSON object";
		return(false);
	}

	static std::string const per_file = "alphaFiles/";
	for (auto const & [key, value] : members) {
		bool keep = true;
		if (key == "alpha") {
			if (!Read_Choice(value, keep, reason)) {
				return(false);
			}
			options.KeepAlpha = keep;
		}
		if (key.starts_with(per_file)) {
			if (!Read_Choice(value, keep, reason)) {
				return(false);
			}
			options.Files[Upper(key.substr(per_file.size()))] = keep;
		}
	}
	return(true);
}
