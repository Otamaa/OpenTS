/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "assetexport.h"

#include <fstream>
#include <system_error>


// Turns a name from an archive into one plain path component, so that it cannot leave the
// export folder.
static std::string Safe_Component(std::string_view text)
{
	std::string safe(text);
	for (char & letter : safe) {
		if (static_cast<unsigned char>(letter) < 32 || std::string_view("<>:\"/\\|?*").find(letter) != std::string_view::npos) {
			letter = '_';
		}
	}
	if (safe.find_first_not_of(". ") == std::string::npos) {
		safe = "_";
	}
	return(safe);
}


std::expected<std::filesystem::path, std::string> Export_Asset(std::filesystem::path const & root, std::string_view source, std::string_view name, std::span<unsigned char const> bytes)
{
	std::filesystem::path const folder = root / "Exports" / Safe_Component(source);

	std::error_code error;
	std::filesystem::create_directories(folder, error);
	if (error) {
		return(std::unexpected("cannot create the export folder: " + error.message()));
	}

	std::filesystem::path const path = folder / Safe_Component(name);
	std::ofstream file(path, std::ios::binary | std::ios::trunc);
	file.write(reinterpret_cast<char const *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	file.close();
	if (!file) {
		return(std::unexpected("cannot write " + path.filename().string()));
	}
	return(path);
}
