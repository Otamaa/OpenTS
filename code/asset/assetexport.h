/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>


// Writes one asset to <root>/Exports/<source>/<name>, replacing an existing file. The source is
// the mix or pak it came from. Returns the path written, or why nothing was.
std::expected<std::filesystem::path, std::string> Export_Asset(std::filesystem::path const & root, std::string_view source, std::string_view name, std::span<unsigned char const> bytes);
