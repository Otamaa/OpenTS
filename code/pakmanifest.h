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

#pragma once

#include <map>
#include <string>


//----------------------------------------------------------------------------
// The optional otspak.json at the root of an archive:
//
//     {
//         "version": "1.2.0",
//         "alpha": "keep",
//         "alphaFiles": { "title.png": "discard" }
//     }
//
// Members this build does not know are ignored, so a newer pak still mounts.
//
// TODO, recommended next, in this order:
//   "format"       integer, raised when the meaning of the manifest changes
//   "name"         display name, apart from the file name
//   "engine"       oldest game build the content works with
//   "requires"     other paks, each with a minimum version
//   "priority"     explicit order, instead of sorting by file name
//   "author", "description"
// Multiplayer also needs a content hash of the mounted paks compared between
// peers, since a version string only says what its author claims.
//----------------------------------------------------------------------------
struct ArtOptionsStruct
{
	bool KeepAlpha = true;
	std::map<std::string, bool> Files;		// Upper case file name to its own choice.

	bool Keeps(std::string const & name) const;

	// Reads "alpha" and "alphaFiles". Each is "keep" or "discard". False, with a
	// reason, if the text is not JSON or a value is something else.
	static bool Parse(std::string const & text, ArtOptionsStruct & options, std::string & reason);
};


struct PakManifestStruct
{
	std::string Version;

	// False, with a reason, unless text is one JSON object with a version string.
	static bool Parse(std::string const & text, PakManifestStruct & manifest, std::string & reason);
};
