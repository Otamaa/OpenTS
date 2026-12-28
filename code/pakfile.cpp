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
// The merged view of every mounted archive.
//----------------------------------------------------------------------------
struct PakEntryStruct
{
	int Archive = -1;
	mz_uint Index = 0;
	int Size = 0;
	std::unique_ptr<std::vector<unsigned char>> Data;		// Empty until first use.
};


// Shape data for one .PNG name.
struct PakShapeStruct
{
	int Archive = -1;
	std::vector<unsigned int> Parts;
	std::unique_ptr<std::vector<unsigned char>> Data;		// Empty until first use.
	bool Failed = false;
};


struct PakStateStruct
{
	std::mutex Lock;
	std::vector<std::unique_ptr<PakArchiveClass>> Archives;
	std::vector<PakInfoStruct> Infos;		// Parallel to Archives.
	std::unordered_map<std::string, PakEntryStruct> Entries;
	std::unordered_map<std::string, PakShapeStruct> Shapes;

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
// PNG art
//----------------------------------------------------------------------------

// Splits "NAME_0007.PNG" into "NAME.PNG" and 7.
static bool Split_Frame(std::string const & key, std::string & set, int & number)
{
	static constexpr std::size_t TAIL = 9;		// "_0007.PNG"
	if (key.size() <= TAIL || key[key.size() - TAIL] != '_') {
		return(false);
	}

	number = 0;
	for (std::size_t at = key.size() - TAIL + 1; at < key.size() - 4; at++) {
		if (key[at] < '0' || key[at] > '9') {
			return(false);
		}
		number = number * 10 + (key[at] - '0');
	}
	set = key.substr(0, key.size() - TAIL) + ".PNG";
	return(true);
}


static void Register_Shape(PakStateStruct & state, std::string const & key, int archive, std::vector<unsigned int> parts)
{
	PakShapeStruct & shape = state.Shapes[key];
	if (shape.Data != nullptr) {
		state.Retired.push_back(std::move(shape.Data));
	}
	shape = PakShapeStruct();
	shape.Archive = archive;
	shape.Parts = std::move(parts);
}


// Offers every PNG under its own name, and each run of numbered frames under the
// name without the number. A run replaces a single PNG of that name. Returns the
// runs, for the listing.
static std::vector<PakFileStruct> Register_Art(PakStateStruct & state, int archive, std::string const & source, std::map<std::string, PakFileStruct> const & files)
{
	std::map<std::string, std::map<int, PakFileStruct const *>> sets;

	for (auto const & [key, file] : files) {
		if (!key.ends_with(".PNG")) {
			continue;
		}
		Register_Shape(state, key, archive, {file.Index});

		std::string set;
		int number = 0;
		if (Split_Frame(key, set, number)) {
			sets[set][number] = &file;
		}
	}

	std::vector<PakFileStruct> runs;
	for (auto const & [key, frames] : sets) {
		if (frames.begin()->first != 0 || frames.rbegin()->first != static_cast<int>(frames.size()) - 1) {
			Log("[Pak] %s: %s is skipped, its frames do not count up from 0000\n", source.c_str(), key.c_str());
			continue;
		}

		PakFileStruct run = *frames.begin()->second;
		run.Key = key;
		run.Size = 0;
		for (auto const & [number, frame] : frames) {
			run.Parts.push_back(frame->Index);
		}
		Register_Shape(state, key, archive, run.Parts);
		runs.push_back(std::move(run));
	}
	return(runs);
}


static bool Build_Shape(PakArchiveClass & archive, std::string const & key, std::vector<unsigned int> const & parts, std::vector<unsigned char> & shp)
{
	std::string reason;
	std::vector<PngImageStruct> images(parts.size());

	for (std::size_t frame = 0; frame < parts.size(); frame++) {
		std::vector<unsigned char> png;
		if (!archive.Extract(parts[frame], png)) {
			reason = "is damaged";
		} else if (PngArt::Decode(png, images[frame], reason)) {
			continue;
		}
		Log("[Pak] %s in %s: frame %d %s\n", key.c_str(), archive.Path.c_str(), static_cast<int>(frame), reason.c_str());
		return(false);
	}

	if (!PngArt::To_Shp(images, shp, reason)) {
		Log("[Pak] %s in %s %s\n", key.c_str(), archive.Path.c_str(), reason.c_str());
		return(false);
	}
	return(true);
}


static bool Prepare_Shape(PakStateStruct & state, std::string const & key, PakShapeStruct & shape)
{
	if (shape.Data != nullptr || shape.Failed) {
		return(!shape.Failed);
	}

	auto data = std::make_unique<std::vector<unsigned char>>();
	if (!Build_Shape(*state.Archives[shape.Archive], key, shape.Parts, *data)) {
		shape.Failed = true;
		return(false);
	}

	shape.Data = std::move(data);
	Log("[Pak] %s is built from %s\n", key.c_str(), state.Archives[shape.Archive]->Path.c_str());
	return(true);
}


std::string PakStore::Png_Name(char const * name)
{
	if (name == nullptr) {
		return(std::string());
	}

	std::string key = Key_Of(name);
	std::size_t const at = key.find(".PNG");
	if (at == std::string::npos || (at + 4 != key.size() && key[at + 4] != '.')) {
		return(std::string());
	}
	key.resize(at + 4);
	return(key);
}


bool PakStore::Find_Shape(char const * name, void const ** data, int * size)
{
	std::string const key = Png_Name(name);
	if (key.empty()) {
		return(false);
	}

	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	auto const found = state.Shapes.find(key);
	if (found == state.Shapes.end()) {
		Log("[Pak] %s was asked for, but no pak or loose folder has it\n", key.c_str());
		return(false);
	}

	PakShapeStruct & shape = found->second;
	if (!Prepare_Shape(state, key, shape)) {
		return(false);
	}

	*data = shape.Data->data();
	*size = static_cast<int>(shape.Data->size());
	return(true);
}


int PakStore::Mount_Loose(std::vector<std::string> const & folders)
{
	auto archive = std::make_unique<PakArchiveClass>();
	archive->Path = "loose PNG";

	std::vector<std::string> paths;
	for (std::string const & folder : folders) {
		std::error_code error;
		for (auto const & item : std::filesystem::recursive_directory_iterator(folder, error)) {
			if (item.is_regular_file(error) && Key_Of(item.path().string()).ends_with(".PNG")) {
				paths.push_back(item.path().string());
			}
		}
	}
	if (paths.empty()) {
		return(0);
	}
	std::ranges::sort(paths);

	std::map<std::string, PakFileStruct> files;
	for (std::string const & path : paths) {
		PakFileStruct file;
		file.Key = Key_Of(path);
		file.Path = path;
		file.Index = static_cast<unsigned int>(archive->Loose.size());
		archive->Loose.push_back(path);
		if (!files.try_emplace(file.Key, file).second) {
			Log("[Pak] %s repeats a name and is ignored\n", path.c_str());
		}
	}

	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	PakInfoStruct info;
	info.Path = archive->Path;
	info.Name = archive->Path;
	info.Loose = true;

	// The disk already serves the files themselves, so only the art is offered.
	std::vector<PakFileStruct> const runs = Register_Art(state, static_cast<int>(state.Archives.size()), info.Name, files);
	for (auto const & [key, file] : files) {
		info.Files.push_back(file);
	}
	info.Files.insert(info.Files.end(), runs.begin(), runs.end());
	std::ranges::sort(info.Files, {}, &PakFileStruct::Key);

	int const count = static_cast<int>(info.Files.size());
	Log("[Pak] %d names from loose PNG art\n", count);
	state.Archives.push_back(std::move(archive));
	state.Infos.push_back(std::move(info));
	return(count);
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
	info.Version = Version_Of(*archive);

	auto const directory = Directory_Of(*archive);
	for (auto const & [key, stat] : directory) {
		int const size = static_cast<int>(stat.m_uncomp_size);
		info.Files.push_back({key, stat.m_filename, stat.m_file_index, size, {}});

		PakEntryStruct & entry = state.Entries[key];
		if (entry.Data != nullptr) {
			state.Retired.push_back(std::move(entry.Data));
		}
		entry.Archive = slot;
		entry.Index = stat.m_file_index;
		entry.Size = size;
	}

	std::vector<PakFileStruct> const runs = Register_Art(state, slot, path, [&] {
		std::map<std::string, PakFileStruct> files;
		for (PakFileStruct const & file : info.Files) {
			files.emplace(file.Key, file);
		}
		return(files);
	}());
	info.Files.insert(info.Files.end(), runs.begin(), runs.end());
	std::ranges::stable_sort(info.Files, {}, &PakFileStruct::Key);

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

	std::string const key = Key_Of(name);
	auto const shape = state.Shapes.find(key);
	if (shape != state.Shapes.end()) {
		return(shape->second.Archive);
	}

	auto const found = state.Entries.find(key);
	return(found != state.Entries.end() ? found->second.Archive : -1);
}


bool PakStore::Read(int archive, PakFileStruct const & file, std::vector<unsigned char> & bytes)
{
	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	if (archive < 0 || archive >= static_cast<int>(state.Archives.size())) {
		return(false);
	}

	PakArchiveClass & source = *state.Archives[archive];
	if (!file.Parts.empty()) {
		return(Build_Shape(source, file.Key, file.Parts, bytes));
	}
	return(source.Extract(file.Index, bytes));
}


void PakStore::Unmount_All(void)
{
	PakStateStruct & state = State();
	std::lock_guard const lock(state.Lock);

	state.Entries.clear();
	state.Retired.clear();
	state.Shapes.clear();
	state.Archives.clear();
	state.Infos.clear();
}
