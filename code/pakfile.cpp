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
#include "pngart.h"

#include <miniz/miniz.h>

#include <algorithm>
#include <climits>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>


//----------------------------------------------------------------------------
// One source of files: an open zip, or a list of loose files on disk.
//----------------------------------------------------------------------------
class PakArchiveClass
{
	public:
		PakArchiveClass(void) = default;
		~PakArchiveClass(void) {if (IsOpen) mz_zip_reader_end(&Zip);}

		PakArchiveClass(PakArchiveClass const &) = delete;
		PakArchiveClass & operator = (PakArchiveClass const &) = delete;

		bool Open(std::string const & path);
		bool Extract(unsigned int index, std::vector<unsigned char> & bytes);

		std::string Path;
		mz_zip_archive Zip = {};
		std::vector<std::string> Loose;		// Used when no zip is open.

	private:
		bool IsOpen = false;
};


bool PakArchiveClass::Open(std::string const & path)
{
	Path = path;
	IsOpen = mz_zip_reader_init_file(&Zip, path.c_str(), 0) != 0;
	return(IsOpen);
}


bool PakArchiveClass::Extract(unsigned int index, std::vector<unsigned char> & bytes)
{
	if (IsOpen) {
		mz_zip_archive_file_stat stat;
		if (!mz_zip_reader_file_stat(&Zip, index, &stat) || stat.m_uncomp_size > INT_MAX) {
			return(false);
		}
		bytes.resize(static_cast<std::size_t>(stat.m_uncomp_size));
		return(mz_zip_reader_extract_to_mem(&Zip, index, bytes.data(), bytes.size(), 0) != 0);
	}

	if (index >= Loose.size()) {
		return(false);
	}
	std::ifstream file(Loose[index], std::ios::binary);
	if (!file) {
		return(false);
	}
	bytes.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
	return(true);
}


//----------------------------------------------------------------------------
// The merged view of every mounted source.
//----------------------------------------------------------------------------
struct PakEntryStruct
{
	int Archive = -1;
	PakFileStruct File;
	std::unique_ptr<std::vector<unsigned char>> Data;		// Empty until first use.
	std::unique_ptr<PakEntryStruct> Fallback;				// Served if this one cannot be built.
	bool Failed = false;
};


struct PakStateStruct
{
	std::mutex Lock;
	std::vector<std::unique_ptr<PakArchiveClass>> Archives;
	std::vector<PakInfoStruct> Infos;		// Parallel to Archives.
	std::unordered_map<std::string, PakEntryStruct> Entries;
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
using DirectoryType = std::map<std::string, PakFileStruct>;


static DirectoryType Index_Files(std::string const & source, std::vector<PakFileStruct> files)
{
	std::ranges::sort(files, {}, &PakFileStruct::Path);

	DirectoryType directory;
	for (PakFileStruct & file : files) {
		file.Key = Key_Of(file.Path);
		if (!directory.try_emplace(file.Key, file).second) {
			Log("[Pak] %s: %s repeats a name and is ignored\n", source.c_str(), file.Path.c_str());
		}
	}
	return(directory);
}


static DirectoryType Directory_Of(PakArchiveClass & archive)
{
	std::vector<PakFileStruct> files;
	mz_uint const count = mz_zip_reader_get_num_files(&archive.Zip);

	for (mz_uint index = 0; index < count; index++) {
		mz_zip_archive_file_stat stat;
		if (mz_zip_reader_file_stat(&archive.Zip, index, &stat) && Is_Usable(stat)) {
			PakFileStruct file;
			file.Path = stat.m_filename;
			file.Index = stat.m_file_index;
			file.Size = static_cast<int>(stat.m_uncomp_size);
			files.push_back(std::move(file));
		}
	}
	return(Index_Files(archive.Path, std::move(files)));
}


//----------------------------------------------------------------------------
// The files that PNG art stands in for
//----------------------------------------------------------------------------

// Splits "NAME_0007" into "NAME" and 7.
static bool Split_Frame(std::string const & stem, std::string & base, int & number)
{
	if (stem.size() < 6 || stem[stem.size() - 5] != '_') {
		return(false);
	}

	number = 0;
	for (std::size_t at = stem.size() - 4; at < stem.size(); at++) {
		if (stem[at] < '0' || stem[at] > '9') {
			return(false);
		}
		number = number * 10 + (stem[at] - '0');
	}
	base = stem.substr(0, stem.size() - 5);
	return(true);
}


static PakFileStruct Converted(std::string key, PakKindType kind, PakFileStruct const & first)
{
	PakFileStruct file;
	file.Key = std::move(key);
	file.Path = first.Path;
	file.Index = first.Index;
	file.Kind = kind;
	return(file);
}


// Frames must count up from zero without a gap, or the whole set is left out.
static void Add_Shape(std::string const & source, std::string const & key, std::map<int, PakFileStruct const *> const & frames, std::vector<PakFileStruct> & made)
{
	if (frames.begin()->first != 0 || frames.rbegin()->first != static_cast<int>(frames.size()) - 1) {
		Log("[Pak] %s: %s is skipped, its PNG frames do not count up from 0000\n", source.c_str(), key.c_str());
		return;
	}

	PakFileStruct file = Converted(key, PAK_SHP, *frames.begin()->second);
	for (auto const & [number, frame] : frames) {
		file.Parts.push_back(frame->Index);
	}
	made.push_back(std::move(file));
}


static std::vector<PakFileStruct> Converted_Files(std::string const & source, DirectoryType const & directory)
{
	std::vector<PakFileStruct> made;
	std::map<std::string, std::map<int, PakFileStruct const *>> shapes;

	for (auto const & [key, file] : directory) {
		if (!key.ends_with(".PNG") || key.size() == 4) {
			continue;
		}

		std::string const stem = key.substr(0, key.size() - 4);
		std::string base;
		int number = 0;
		if (Split_Frame(stem, base, number)) {
			std::string const target = base.contains('.') ? base : base + ".SHP";
			shapes[target][number] = &file;
			continue;
		}

		PakFileStruct picture = Converted(stem + ".PCX", PAK_PCX, file);
		picture.Parts.push_back(file.Index);
		made.push_back(std::move(picture));
	}

	for (auto const & [key, frames] : shapes) {
		Add_Shape(source, key, frames, made);
	}
	return(made);
}


//----------------------------------------------------------------------------
// Building an entry's bytes
//----------------------------------------------------------------------------
static bool Decode_Part(PakArchiveClass & archive, unsigned int index, PngImageStruct & image, std::string & reason)
{
	std::vector<unsigned char> png;
	if (!archive.Extract(index, png)) {
		reason = "is damaged";
		return(false);
	}
	return(PngArt::Decode(png, image, reason));
}


static bool Build(PakArchiveClass & archive, PakFileStruct const & file, std::vector<unsigned char> & bytes)
{
	if (file.Kind == PAK_FILE) {
		if (archive.Extract(file.Index, bytes)) {
			return(true);
		}
		Log("[Pak] %s in %s is damaged\n", file.Key.c_str(), archive.Path.c_str());
		return(false);
	}

	std::string reason;
	std::vector<PngImageStruct> images(file.Parts.size());
	for (std::size_t part = 0; part < file.Parts.size(); part++) {
		if (!Decode_Part(archive, file.Parts[part], images[part], reason)) {
			Log("[Pak] %s in %s: PNG %d %s\n", file.Key.c_str(), archive.Path.c_str(), static_cast<int>(part), reason.c_str());
			return(false);
		}
	}

	if (file.Kind == PAK_PCX) {
		bytes = PngArt::To_Pcx(images.front());
		return(true);
	}
	if (PngArt::To_Shp(images, bytes, reason)) {
		return(true);
	}
	Log("[Pak] %s in %s %s\n", file.Key.c_str(), archive.Path.c_str(), reason.c_str());
	return(false);
}


// Builds the entry once. A failure is remembered, so it is logged once.
static bool Prepare(PakStateStruct & state, PakEntryStruct & entry)
{
	if (entry.Data != nullptr || entry.Failed) {
		return(!entry.Failed);
	}

	auto data = std::make_unique<std::vector<unsigned char>>();
	if (!Build(*state.Archives[entry.Archive], entry.File, *data)) {
		entry.Failed = true;
		return(false);
	}

	// One spare byte, so that an empty file still has an address.
	entry.File.Size = static_cast<int>(data->size());
	data->push_back(0);
	entry.Data = std::move(data);
	Log("[Pak] %s is served from %s\n", entry.File.Key.c_str(), state.Archives[entry.Archive]->Path.c_str());
	return(true);
}


// Puts a file in front of whatever had the name.
static void Add_Entry(PakStateStruct & state, int archive, PakFileStruct const & file)
{
	PakEntryStruct & entry = state.Entries[file.Key];
	if (entry.Archive >= 0) {
		auto older = std::make_unique<PakEntryStruct>(std::move(entry));
		entry = PakEntryStruct();
		entry.Fallback = std::move(older);
	}
	entry.Archive = archive;
	entry.File = file;
}


// Stored files go in first, so that a PNG conversion lands in front of them.
static void Add_Source(PakStateStruct & state, std::unique_ptr<PakArchiveClass> archive, PakInfoStruct info, DirectoryType const & stored, std::vector<PakFileStruct> const & made)
{
	int const slot = static_cast<int>(state.Archives.size());

	for (PakFileStruct const & file : made) {
		info.Files.push_back(file);
	}
	for (auto const & [key, file] : stored) {
		info.Files.push_back(file);
		info.Files.back().Replaced = std::ranges::any_of(made, [&](PakFileStruct const & other) {return(other.Key == key);});
		Add_Entry(state, slot, info.Files.back());
	}
	for (PakFileStruct const & file : made) {
		Add_Entry(state, slot, file);
	}
	std::ranges::stable_sort(info.Files, {}, &PakFileStruct::Key);

	state.Archives.push_back(std::move(archive));
	state.Infos.push_back(std::move(info));
}


// The entry that answers for a name, skipping those known to be broken.
static PakEntryStruct * Winner(PakStateStruct & state, char const * name)
{
	auto const found = state.Entries.find(Key_Of(name));
	if (found == state.Entries.end()) {
		return(nullptr);
	}

	PakEntryStruct * entry = &found->second;
	while (entry != nullptr && entry->Failed) {
		entry = entry->Fallback.get();
	}
	return(entry);
}


// The archive's version, or empty. A bad manifest does not stop the mount.
static std::string Version_Of(PakArchiveClass & archive)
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
		if (!PakManifestStruct::Parse(text, manifest, reason)) {
			Log("[Pak] %s: otspak.json %s\n", archive.Path.c_str(), reason.c_str());
		}
		return(manifest.Version);
	}
	return(std::string());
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

	PakInfoStruct info;
	info.Path = path;
	info.Name = std::filesystem::path(path).filename().string();
	info.Version = Version_Of(*archive);

	DirectoryType const stored = Directory_Of(*archive);
	std::vector<PakFileStruct> const made = Converted_Files(path, stored);
	Log("[Pak] mounted %s, version %s, %d files, %d from PNG\n", path.c_str(), info.Version.empty() ? "none" : info.Version.c_str(), static_cast<int>(stored.size()), static_cast<int>(made.size()));

	Add_Source(state, std::move(archive), std::move(info), stored, made);
	return(true);
}


int PakStore::Mount_Loose(std::vector<std::string> const & folders)
{
	auto archive = std::make_unique<PakArchiveClass>();
	archive->Path = "loose PNG";

	std::vector<PakFileStruct> files;
	for (std::string const & folder : folders) {
		std::error_code error;
		for (auto const & item : std::filesystem::recursive_directory_iterator(folder, error)) {
			std::string const path = item.path().string();
			if (!item.is_regular_file(error) || !Key_Of(path).ends_with(".PNG")) {
				continue;
			}
			PakFileStruct file;
			file.Path = path;
			file.Index = static_cast<unsigned int>(archive->Loose.size());
			archive->Loose.push_back(path);
			files.push_back(std::move(file));
		}
	}

	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	// Only the conversions are listed. The disk already serves the PNGs themselves.
	std::vector<PakFileStruct> const made = Converted_Files(archive->Path, Index_Files(archive->Path, std::move(files)));
	if (made.empty()) {
		return(0);
	}

	PakInfoStruct info;
	info.Path = archive->Path;
	info.Name = archive->Path;
	Log("[Pak] %d files from loose PNG art\n", static_cast<int>(made.size()));
	Add_Source(state, std::move(archive), std::move(info), DirectoryType(), made);
	return(static_cast<int>(made.size()));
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
	return(Winner(state, name) != nullptr);
}


bool PakStore::Find(char const * name, void const ** data, int * size)
{
	if (name == nullptr) {
		return(false);
	}

	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	// Each failure marks its entry, so the next round reaches the one behind it.
	PakEntryStruct * entry = Winner(state, name);
	while (entry != nullptr && !Prepare(state, *entry)) {
		entry = Winner(state, name);
	}
	if (entry == nullptr) {
		return(false);
	}

	*data = entry->Data->data();
	*size = entry->File.Size;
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

	PakEntryStruct const * const entry = Winner(state, name);
	return(entry != nullptr ? entry->Archive : -1);
}


bool PakStore::Read(int archive, PakFileStruct const & file, std::vector<unsigned char> & bytes)
{
	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	if (archive < 0 || archive >= static_cast<int>(state.Archives.size())) {
		return(false);
	}
	return(Build(*state.Archives[archive], file, bytes));
}


void PakStore::Unmount_All(void)
{
	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	state.Entries.clear();
	state.Archives.clear();
	state.Infos.clear();
}
