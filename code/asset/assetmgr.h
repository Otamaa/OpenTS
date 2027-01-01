/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

class MixFileClass;


struct AssetManager
{
	using Bytes = std::vector<unsigned char>;
	using Blob = std::shared_ptr<Bytes const>;

	struct Usage
	{
		int Live = 0;							// File objects open on it now.
		unsigned Opens = 0;
		unsigned Pointers = 0;					// Raw pointers handed out; their release cannot be observed.
		MixFileClass const * Mix = nullptr;		// Null for a loose file or a pak entry.
		std::string Pak;						// Archive file name, when a pak served it.
	};

	struct Entry
	{
		std::int32_t Crc;
		int Offset;
		int Size;
	};

	struct MixRecord
	{
		std::string Path;		// Full disk path, empty when the mix is inside another.
		std::string Parent;
	};

	struct DiskFile
	{
		std::string Folder;
		std::string Name;
		std::string Path;
		std::uint64_t Size = 0;
		bool IsMix = false;
		int DataStart = 0;
		bool Encrypted = false;	// The mix directory is encrypted on disk.
		std::vector<Entry> Entries;
	};

	struct Retained
	{
		std::string Name;
		std::unique_ptr<char[]> Data;
		int Size;
	};

	struct State
	{
		std::recursive_mutex Lock;
		std::string Root;
		bool Hold = false;
		std::unordered_map<std::string, Usage> Used;
		std::unordered_map<void const *, std::string> OpenFiles;
		std::unordered_map<std::int32_t, std::string> Names;
		std::unordered_map<std::string, std::weak_ptr<Bytes const>> Loaded;
		std::vector<Blob> Held;
		std::unordered_map<std::string, std::string> OverridePaths;
		std::unordered_map<std::string, Blob> Overrides;	// Never erased: the engine keeps the pointers.
		std::unordered_map<MixFileClass const *, MixRecord> Mixes;
		std::vector<Retained> Graveyard;
		std::vector<DiskFile> Disk;
		std::vector<DiskFile> Assets;				// Everything under Root; Folder is relative to it.
		std::vector<std::string> AssetFolders;		// Relative to Root, with forward slashes.
	};

	static State & Data(void);

	static void Install(char const * root);
	static void Mount_Extra_Mixes(void);
	static void Rescan(void);

	// Loads by name through the game's search order. The blob stays counted while a caller
	// keeps it, and stays in memory after that when Data().Hold is set.
	static Blob Load(char const * name);
	// Reads the same way without counting it or keeping it, for previews.
	static Blob Peek(char const * name);

	// Reads one entry of a particular mix, whether or not it wins the search.
	static Blob Read_Entry(MixFileClass const & mix, Entry const & entry);
	static Blob Read_Entry(DiskFile const & mix, Entry const & entry);
	static Blob Read_Disk(std::string const & path);

	// True if the game itself looks for files in this folder of the asset tree.
	static bool Reads_Folder(std::string const & folder);

	static std::vector<MixFileClass const *> Mounted(void);		// In search order.
	static std::vector<Entry> Entries(MixFileClass const & mix);
	static char const * Mix_Name(MixFileClass const & mix);
	static bool Is_Resident(MixFileClass const & mix);
	static int Data_Size(MixFileClass const & mix);
	static int Data_Start(MixFileClass const & mix);
	static bool Is_Encrypted(MixFileClass const & mix);

	static std::string Key(char const * name);					// Upper case, directory removed.
	static std::int32_t Crc(std::string const & key);
	static std::string Name_Of(std::int32_t crc);

	static void Draw(bool * open);
	static void Release_UI(void);
};
