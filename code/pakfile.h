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

#include <string>
#include <vector>


//----------------------------------------------------------------------------
// .otspak archives: ordinary zip files whose entries override MIX contents.
//
// PNG art never stands in for another name. It is used where its own .PNG name is
// asked for: MYICON.PNG gives shape data built from myicon.png, or from frames
// myicon_0000.png, myicon_0001.png and on. A PCX loader reads a .PNG directly.
//
// As in a MIX, a file is known by its name alone, whatever folder holds it in
// the zip, and case does not matter. A loose file on disk still wins.
//
// An entry is unpacked on first use and kept until the program ends, because the
// engine holds on to the pointers it is given.
//----------------------------------------------------------------------------
// One file of one mounted archive, whether or not it wins the search.
struct PakFileStruct
{
	std::string Key;		// Upper case name the game asks for.
	std::string Path;		// Where it sits inside the zip.
	unsigned int Index = 0;
	int Size = 0;
	std::vector<unsigned int> Parts;		// Set for a run of numbered PNG frames.
};


struct PakInfoStruct
{
	std::string Path;
	std::string Name;		// File name of the archive.
	std::string Version;	// From otspak.json, empty without a usable one.
	bool Loose = false;		// PNG files on disk, not an archive.
	std::vector<PakFileStruct> Files;		// Sorted by Key.
};


struct PakStore
{
	// Set by the game to route messages to its log.
	static inline void (*Report)(char const * text) = nullptr;

	// Mounts every .otspak in the folder. A name that sorts later wins.
	static int Mount_Folder(std::string const & folder);

	// The newest mount wins. Returns false if the file is not a readable zip.
	static bool Mount(std::string const & path);

	// Mounts the PNG art lying loose in these folders. It beats every archive
	// mounted before it. Returns the number of names it offers.
	static int Mount_Loose(std::vector<std::string> const & folders);

	// The .PNG name inside an art request, or empty. The engine appends its own
	// extension to art names, so MYICON.PNG.SHP asks for MYICON.PNG.
	static std::string Png_Name(char const * name);

	// Shape data built from the PNG art of this name, kept until the program ends.
	static bool Find_Shape(char const * name, void const ** data, int * size);

	static bool Contains(char const * name);

	// Hands out the unpacked bytes. False if no archive has the name or the
	// entry is damaged.
	static bool Find(char const * name, void const ** data, int * size);

	// In mount order, so the last one wins. Mount and read on the game thread.
	static std::vector<PakInfoStruct> const & Archives(void);

	// The position in Archives() of the one that serves the name, or -1.
	static int Source_Of(char const * name);

	// A private copy of any listed file, shadowed ones included. Nothing is kept.
	static bool Read(int archive, PakFileStruct const & file, std::vector<unsigned char> & bytes);

	// Drops every archive and pointer. Only tests may call this.
	static void Unmount_All(void);
};
