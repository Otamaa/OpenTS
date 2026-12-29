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

#include "pakfile.h"
#include "pakmanifest.h"

#include <miniz/miniz.h>

#include <algorithm>
#include <climits>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>


//----------------------------------------------------------------------------
// One open zip file.
//----------------------------------------------------------------------------
class PakArchiveClass
{
	public:
		PakArchiveClass(void) = default;
		~PakArchiveClass(void) {if (IsOpen) mz_zip_reader_end(&Zip);}

		PakArchiveClass(PakArchiveClass const &) = delete;
		PakArchiveClass & operator = (PakArchiveClass const &) = delete;

		bool Open(std::string const & path);

		std::string Path;
		mz_zip_archive Zip = {};

	private:
		bool IsOpen = false;
};


bool PakArchiveClass::Open(std::string const & path)
{
	Path = path;
	IsOpen = mz_zip_reader_init_file(&Zip, path.c_str(), 0) != 0;
	return(IsOpen);
}


//----------------------------------------------------------------------------
// The merged view of every mounted archive.
//----------------------------------------------------------------------------
struct PakEntryStruct
{
	int Archive = -1;
	mz_uint Index = 0;
	int Size = 0;
	std::unique_ptr<std::vector<unsigned char>> Data;		// Empty until first use.
};


struct PakStateStruct
{
	std::mutex Lock;
	std::vector<std::unique_ptr<PakArchiveClass>> Archives;
	std::vector<PakInfoStruct> Infos;		// Parallel to Archives.
	std::unordered_map<std::string, PakEntryStruct> Entries;

	// Bytes replaced by a later mount. Pointers to them may still be held.
	std::vector<std::unique_ptr<std::vector<unsigned char>>> Retired;
};


// Never destroyed, so pointers stay good during static destruction.
static PakStateStruct & State(void)
{
	static PakStateStruct * const state = new PakStateStruct;
	return(*state);
}


static void Log(char const * format, ...)
{
	if (PakStore::Report == nullptr) {
		return;
	}

	char text[512];
	va_list arguments;
	va_start(arguments, format);
	std::vsnprintf(text, sizeof(text), format, arguments);
	va_end(arguments);
	PakStore::Report(text);
}


// Upper case with any directory removed, or empty for a folder.
static std::string Key_Of(std::string const & name)
{
	std::string::size_type const slash = name.find_last_of("/\\");
	std::string key = (slash == std::string::npos) ? name : name.substr(slash + 1);
	for (char & letter : key) {
		if (letter >= 'a' && letter <= 'z') {
			letter = static_cast<char>(letter - 'a' + 'A');
		}
	}
	return(key);
}


static constexpr char const * MANIFEST_NAME = "OTSPAK.JSON";
static constexpr mz_uint64 MANIFEST_LIMIT = 64 * 1024;


// Only the one at the root describes the archive. A deeper one is an ordinary file.
static bool Is_Manifest(std::string const & name)
{
	return(name.find_first_of("/\\") == std::string::npos && Key_Of(name) == MANIFEST_NAME);
}


static bool Is_Usable(mz_zip_archive_file_stat const & stat)
{
	if (stat.m_is_directory || !stat.m_is_supported || stat.m_uncomp_size > INT_MAX) {
		return(false);
	}

	std::string const name = stat.m_filename;
	std::string const key = Key_Of(name);

	// Archivers on macOS add shadow copies under these names.
	if (key.empty() || name.starts_with("__MACOSX/") || key.starts_with("._") || Is_Manifest(name)) {
		return(false);
	}

	// A MIX is read in blocks from disk, which a zip entry cannot offer.
	if (key.ends_with(".MIX")) {
		Log("[Pak] %s is skipped: a MIX inside a pak is not supported\n", stat.m_filename);
		return(false);
	}
	return(true);
}


// The archive's usable files by key. Of two with one name, the first path wins.
static std::map<std::string, mz_zip_archive_file_stat> Directory_Of(PakArchiveClass & archive)
{
	std::vector<mz_zip_archive_file_stat> files;
	mz_uint const count = mz_zip_reader_get_num_files(&archive.Zip);

	for (mz_uint index = 0; index < count; index++) {
		mz_zip_archive_file_stat stat;
		if (mz_zip_reader_file_stat(&archive.Zip, index, &stat) && Is_Usable(stat)) {
			files.push_back(stat);
		}
	}

	std::ranges::sort(files, {}, [](auto const & stat) {return(std::string(stat.m_filename));});

	std::map<std::string, mz_zip_archive_file_stat> directory;
	for (mz_zip_archive_file_stat const & stat : files) {
		if (!directory.try_emplace(Key_Of(stat.m_filename), stat).second) {
			Log("[Pak] %s: %s repeats a name and is ignored\n", archive.Path.c_str(), stat.m_filename);
		}
	}
	return(directory);
}


// The archive's version, or empty. A bad manifest does not stop the mount.
static std::string Version_Of(PakArchiveClass & archive, ArtOptionsStruct & art)
{
	mz_uint const count = mz_zip_reader_get_num_files(&archive.Zip);
	for (mz_uint index = 0; index < count; index++) {
		mz_zip_archive_file_stat stat;
		if (!mz_zip_reader_file_stat(&archive.Zip, index, &stat) || stat.m_is_directory || !Is_Manifest(stat.m_filename)) {
			continue;
		}

		std::string text(static_cast<std::size_t>(std::min(stat.m_uncomp_size, MANIFEST_LIMIT)), '\0');
		if (stat.m_uncomp_size > MANIFEST_LIMIT || !mz_zip_reader_extract_to_mem(&archive.Zip, index, text.data(), text.size(), 0)) {
			Log("[Pak] %s: otspak.json is damaged or too large\n", archive.Path.c_str());
			return(std::string());
		}

		PakManifestStruct manifest;
		std::string reason;
		if (!ArtOptionsStruct::Parse(text, art, reason)) {
			Log("[Pak] %s: otspak.json %s\n", archive.Path.c_str(), reason.c_str());
		}
		if (!PakManifestStruct::Parse(text, manifest, reason)) {
			Log("[Pak] %s: otspak.json %s\n", archive.Path.c_str(), reason.c_str());
		}
		return(manifest.Version);
	}
	return(std::string());
}


static bool Unpack(PakArchiveClass & archive, std::string const & key, PakEntryStruct & entry)
{
	// One spare byte, so that an empty file still has an address.
	auto data = std::make_unique<std::vector<unsigned char>>(static_cast<std::size_t>(entry.Size) + 1);

	if (!mz_zip_reader_extract_to_mem(&archive.Zip, entry.Index, data->data(), static_cast<std::size_t>(entry.Size), 0)) {
		Log("[Pak] %s in %s is damaged\n", key.c_str(), archive.Path.c_str());
		return(false);
	}

	entry.Data = std::move(data);
	Log("[Pak] %s is served from %s\n", key.c_str(), archive.Path.c_str());
	return(true);
}


//----------------------------------------------------------------------------
// PakStore
//----------------------------------------------------------------------------
bool PakStore::Mount(std::string const & path)
{
	auto archive = std::make_unique<PakArchiveClass>();
	if (!archive->Open(path)) {
		Log("[Pak] %s is not a readable zip archive\n", path.c_str());
		return(false);
	}

	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	int const slot = static_cast<int>(state.Archives.size());
	PakInfoStruct info;
	info.Path = path;
	info.Name = std::filesystem::path(path).filename().string();
	info.Version = Version_Of(*archive, info.Art);

	auto const directory = Directory_Of(*archive);
	for (auto const & [key, stat] : directory) {
		int const size = static_cast<int>(stat.m_uncomp_size);
		info.Files.push_back({key, stat.m_filename, stat.m_file_index, size});

		PakEntryStruct & entry = state.Entries[key];
		if (entry.Data != nullptr) {
			state.Retired.push_back(std::move(entry.Data));
		}
		entry.Archive = slot;
		entry.Index = stat.m_file_index;
		entry.Size = size;
	}

	Log("[Pak] mounted %s, version %s, %d files\n", path.c_str(), info.Version.empty() ? "none" : info.Version.c_str(), static_cast<int>(directory.size()));
	state.Archives.push_back(std::move(archive));
	state.Infos.push_back(std::move(info));
	return(true);
}


int PakStore::Mount_Folder(std::string const & folder)
{
	std::error_code error;
	std::vector<std::pair<std::string, std::string>> found;		// Key, path.

	for (auto const & item : std::filesystem::directory_iterator(folder, error)) {
		std::string const path = item.path().string();
		std::string const key = Key_Of(path);
		if (item.is_regular_file(error) && key.ends_with(".OTSPAK")) {
			found.emplace_back(key, path);
		}
	}
	std::ranges::sort(found);

	int mounted = 0;
	for (auto const & [key, path] : found) {
		mounted += Mount(path) ? 1 : 0;
	}
	return(mounted);
}


bool PakStore::Contains(char const * name)
{
	if (name == nullptr) {
		return(false);
	}

	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);
	return(state.Entries.contains(Key_Of(name)));
}


bool PakStore::Find(char const * name, void const ** data, int * size)
{
	if (name == nullptr) {
		return(false);
	}

	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	auto const found = state.Entries.find(Key_Of(name));
	if (found == state.Entries.end()) {
		return(false);
	}

	PakEntryStruct & entry = found->second;
	if (entry.Data == nullptr && !Unpack(*state.Archives[entry.Archive], found->first, entry)) {
		return(false);
	}

	*data = entry.Data->data();
	*size = entry.Size;
	return(true);
}


std::vector<PakInfoStruct> const & PakStore::Archives(void)
{
	return(State().Infos);
}


int PakStore::Source_Of(char const * name)
{
	if (name == nullptr) {
		return(-1);
	}

	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	auto const found = state.Entries.find(Key_Of(name));
	return(found != state.Entries.end() ? found->second.Archive : -1);
}


bool PakStore::Read(int archive, PakFileStruct const & file, std::vector<unsigned char> & bytes)
{
	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	if (archive < 0 || archive >= static_cast<int>(state.Archives.size())) {
		return(false);
	}

	bytes.resize(static_cast<std::size_t>(file.Size));
	return(mz_zip_reader_extract_to_mem(&state.Archives[archive]->Zip, file.Index, bytes.data(), bytes.size(), 0) != 0);
}


std::size_t PakStore::Cached_Bytes(int archive)
{
	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	std::size_t total = 0;
	for (auto const & [key, entry] : state.Entries) {
		if (entry.Archive == archive && entry.Data != nullptr) {
			total += entry.Data->size();
		}
	}
	return(total);
}


void PakStore::Unmount_All(void)
{
	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	state.Entries.clear();
	state.Retired.clear();
	state.Archives.clear();
	state.Infos.clear();
}
