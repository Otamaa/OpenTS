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

#include "pakrecord.h"

#include <map>
#include <sstream>


static constexpr char const * CUT_MARK = "...";


// Tabs and line ends separate the record, so neither may appear inside a value.
static std::string Flatten(std::string text)
{
	for (char & letter : text) {
		if (static_cast<unsigned char>(letter) < 0x20) {
			letter = ' ';
		}
	}
	return(text);
}


// Upper case name to version.
static std::map<std::string, std::string> Versions_Of(std::vector<PakInfoStruct> const & paks)
{
	std::map<std::string, std::string> versions;
	for (PakInfoStruct const & pak : paks) {
		std::string name = Flatten(pak.Name);
		for (char & letter : name) {
			if (letter >= 'a' && letter <= 'z') {
				letter = static_cast<char>(letter - 'a' + 'A');
			}
		}
		versions[name] = Flatten(pak.Version);
	}
	return(versions);
}


static std::string Named(std::string const & version)
{
	return(version.empty() ? std::string("no version") : "version " + version);
}


std::string PakRecord::Describe(std::vector<PakInfoStruct> const & paks)
{
	std::string record = "1\n";
	for (auto const & [name, version] : Versions_Of(paks)) {
		std::string const line = name + '\t' + version + '\n';
		if (record.size() + line.size() > LIMIT) {
			record += CUT_MARK;
			break;
		}
		record += line;
	}
	return(record);
}


std::vector<std::string> PakRecord::Compare(std::string const & record, std::vector<PakInfoStruct> const & paks)
{
	std::vector<std::string> differences;
	std::istringstream lines(record);
	std::string line;
	if (!std::getline(lines, line) || line != "1") {
		return(differences);
	}

	std::map<std::string, std::string> mounted = Versions_Of(paks);
	bool complete = true;

	while (std::getline(lines, line)) {
		if (line == CUT_MARK) {
			complete = false;
			break;
		}

		std::string::size_type const tab = line.find('\t');
		if (tab == std::string::npos) {
			continue;
		}
		std::string const name = line.substr(0, tab);
		std::string const version = line.substr(tab + 1);

		auto const found = mounted.find(name);
		if (found == mounted.end()) {
			differences.push_back(name + " is missing, the save used " + Named(version));
			continue;
		}
		if (found->second != version) {
			differences.push_back(name + " is " + Named(found->second) + ", the save used " + Named(version));
		}
		mounted.erase(found);
	}

	// A record cut short cannot say which paks are new.
	if (complete) {
		for (auto const & [name, version] : mounted) {
			differences.push_back(name + " was not there when the game was saved");
		}
	}
	return(differences);
}
