/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "asset/assetmgr.h"

#include "_pk.h"
#include "asset/assetdecode.h"
#include "asset/assethooks.h"
#include "ccfile.h"
#include "cdfile.h"
#include "crc.h"
#include "dbgprint.h"
#include "mixfile.h"
#include "artcatalog.h"
#include "pakfile.h"

#include <algorithm>
#include <format>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>


// Set while the manager does its own reading, so that it is not counted as game use.
static thread_local bool _Quiet = false;

static char const * const _Folders[] = {
	"mix", "rules", "maps", "shapes", "voxels", "palettes", "images", "audio", "movies", "misc"
};

static char const _NameDatabase[] = "LOCAL MIX DATABASE.DAT";


static std::string Key_Path(std::string const & folder)
{
	std::error_code error;
	std::string path = std::filesystem::weakly_canonical(folder, error).string();
	while (!path.empty() && (path.back() == '\\' || path.back() == '/')) {
		path.pop_back();
	}
	std::ranges::transform(path, path.begin(), [](unsigned char c) { return((char)std::toupper(c)); });
	return(path);
}


struct AssetQuietScope
{
	bool Previous = _Quiet;
	AssetQuietScope(void) { _Quiet = true; }
	~AssetQuietScope(void) { _Quiet = Previous; }
};


//----------------------------------------------------------------------------
// Names
//----------------------------------------------------------------------------

AssetManager::State & AssetManager::Data(void)
{
	// Never destroyed: file and mix objects may be released after static destructors start.
	static State * state = new State;
	return(*state);
}


std::string AssetManager::Key(char const * name)
{
	if (name == nullptr) {
		return(std::string());
	}

	char const * base = name;
	for (char const * at = name; *at != '\0'; at++) {
		if (*at == '\\' || *at == '/' || *at == ':') {
			base = at + 1;
		}
	}

	std::string key(base);
	std::ranges::transform(key, key.begin(), [](unsigned char c) { return((char)std::toupper(c)); });
	return(key);
}


std::int32_t AssetManager::Crc(std::string const & key)
{
	return((std::int32_t)CRCEngine()(key.c_str(), (int)key.size()));
}


std::string AssetManager::Name_Of(std::int32_t crc)
{
	State & state = Data();
	std::lock_guard lock(state.Lock);

	auto found = state.Names.find(crc);
	return(found != state.Names.end() ? found->second : std::string());
}


static std::string Remember(char const * name)
{
	std::string key = AssetManager::Key(name);
	if (!key.empty()) {
		AssetManager::Data().Names.try_emplace(AssetManager::Crc(key), key);
	}
	return(key);
}


// The file name of the pak that holds a name, or empty.
static std::string Pak_Serving(char const * name)
{
	int const source = PakStore::Source_Of(name);
	return(source < 0 ? std::string() : PakStore::Archives()[source].Name);
}


// The sound banks the engine looks for, so that their mix entries are labelled.
static void Learn_Bank_Names(void)
{
	std::vector<std::string> banks{ "AUDIO", "ARES" };
	for (int index = 1; index < 100; index++) {
		banks.push_back(std::format("AUDIO{:02}", index));
	}
	for (std::string const & bank : banks) {
		Remember((bank + ".IDX").c_str());
		Remember((bank + ".BAG").c_str());
	}
}


// Gives pak names to the hash table, so that mix entries they replace are labelled.
static void Learn_Pak_Names(void)
{
	for (PakInfoStruct const & pak : PakStore::Archives()) {
		for (PakFileStruct const & file : pak.Files) {
			Remember(file.Key.c_str());
		}
	}
}


//----------------------------------------------------------------------------
// Reading
//----------------------------------------------------------------------------

AssetManager::Blob AssetManager::Read_Disk(std::string const & path)
{
	std::ifstream file(path, std::ios::binary | std::ios::ate);
	if (!file) {
		return(nullptr);
	}

	std::streamoff size = file.tellg();
	if (size < 0) {
		return(nullptr);
	}

	auto bytes = std::make_shared<Bytes>((size_t)size);
	file.seekg(0);
	if (size > 0 && !file.read((char *)bytes->data(), size)) {
		return(nullptr);
	}
	return(bytes);
}


static AssetManager::Blob Read_Named(char const * name)
{
	CCFileClass file(name);
	if (!file.Is_Available() || !file.Open(FileClass::READ)) {
		return(nullptr);
	}

	int size = file.Size();
	if (size < 0) {
		return(nullptr);
	}

	auto bytes = std::make_shared<AssetManager::Bytes>((size_t)size);
	if (size > 0 && file.Read(bytes->data(), size) != size) {
		return(nullptr);
	}
	return(bytes);
}


AssetManager::Blob AssetManager::Peek(char const * name)
{
	AssetQuietScope quiet;
	return(Read_Named(name));
}


AssetManager::Blob AssetManager::Load(char const * name)
{
	State & state = Data();
	std::lock_guard lock(state.Lock);

	std::string key = Remember(name);
	if (key.empty()) {
		return(nullptr);
	}
	if (Blob live = state.Loaded[key].lock()) {
		return(live);
	}

	Blob bytes = Read_Named(name);
	if (bytes == nullptr) {
		return(nullptr);
	}

	state.Loaded[key] = bytes;
	if (state.Hold) {
		state.Held.push_back(bytes);
	}
	return(bytes);
}


AssetManager::Blob AssetManager::Read_Entry(MixFileClass const & mix, Entry const & entry)
{
	if (entry.Size < 0 || entry.Offset < 0 || (std::int64_t)entry.Offset + entry.Size > mix.DataSize) {
		return(nullptr);
	}

	auto bytes = std::make_shared<Bytes>((size_t)entry.Size);
	if (mix.Data != nullptr) {
		std::memcpy(bytes->data(), (char const *)mix.Data + entry.Offset, bytes->size());
		return(bytes);
	}

	AssetQuietScope quiet;
	CCFileClass file(mix.Filename);
	if (!file.Open(FileClass::READ)) {
		return(nullptr);
	}

	// The same positioning MixFileClass::Cache uses to reach the data section.
	if (file.Is_Resident()) {
		file.Seek(mix.DataStart + entry.Offset, SEEK_SET);
	} else {
		file.Bias(0);
		file.Bias(mix.DataStart);
		file.Seek(entry.Offset, SEEK_SET);
	}

	if (file.Read(bytes->data(), entry.Size) != entry.Size) {
		return(nullptr);
	}
	return(bytes);
}


AssetManager::Blob AssetManager::Read_Entry(DiskFile const & mix, Entry const & entry)
{
	if (entry.Size < 0 || entry.Offset < 0 || (std::uint64_t)mix.DataStart + entry.Offset + entry.Size > mix.Size) {
		return(nullptr);
	}

	std::ifstream file(mix.Path, std::ios::binary);
	auto bytes = std::make_shared<Bytes>((size_t)entry.Size);
	file.seekg(mix.DataStart + entry.Offset);
	if (!file.read((char *)bytes->data(), entry.Size)) {
		return(nullptr);
	}
	return(bytes);
}


//----------------------------------------------------------------------------
// Mounted mixes
//----------------------------------------------------------------------------

std::vector<MixFileClass const *> AssetManager::Mounted(void)
{
	std::vector<MixFileClass const *> mixes;
	for (MixFileClass * mix = MixFileClass::List.First(); mix->Is_Valid(); mix = mix->Next()) {
		mixes.push_back(mix);
	}
	return(mixes);
}


std::vector<AssetManager::Entry> AssetManager::Entries(MixFileClass const & mix)
{
	std::vector<Entry> entries;
	entries.reserve((size_t)std::max(mix.Count, 0));
	for (int index = 0; index < mix.Count; index++) {
		MixFileClass::SubBlock const & block = mix.HeaderBuffer[index];
		entries.push_back({ block.CRC, block.Offset, block.Size });
	}
	return(entries);
}


char const * AssetManager::Mix_Name(MixFileClass const & mix) { return(mix.Filename); }
bool AssetManager::Is_Resident(MixFileClass const & mix) { return(mix.Data != nullptr); }
int AssetManager::Data_Size(MixFileClass const & mix) { return(mix.DataSize); }
int AssetManager::Data_Start(MixFileClass const & mix) { return(mix.DataStart); }
bool AssetManager::Is_Encrypted(MixFileClass const & mix) { return(mix.IsEncrypted); }


// Reads the XCC name list that many mod archives carry.
static void Learn_Names(AssetManager::Blob const & blob)
{
	static size_t const HEADER = 52;		// 32 byte signature and five 32 bit fields.

	if (blob == nullptr || blob->size() <= HEADER || std::memcmp(blob->data(), "XCC by Olaf", 11) != 0) {
		return;
	}

	char const * at = (char const *)blob->data() + HEADER;
	char const * end = (char const *)blob->data() + blob->size();
	while (at < end) {
		size_t length = strnlen(at, (size_t)(end - at));
		Remember(std::string(at, length).c_str());
		at += length + 1;
	}
}


template<class SOURCE>
static void Learn_From(SOURCE const & mix, std::vector<AssetManager::Entry> const & entries)
{
	std::int32_t wanted = AssetManager::Crc(_NameDatabase);
	for (AssetManager::Entry const & entry : entries) {
		if (entry.Crc == wanted) {
			Learn_Names(AssetManager::Read_Entry(mix, entry));
			return;
		}
	}
}


//----------------------------------------------------------------------------
// Disk scan
//----------------------------------------------------------------------------

// Reads a mix directory without leaving the archive mounted.
static void Probe_Mix(AssetManager::DiskFile & file, std::vector<AssetManager::Entry> & entries, int & datastart, bool & encrypted)
{
	AssetQuietScope quiet;
	try {
		auto probe = std::make_unique<MixFileClass>(file.Path.c_str(), &FastKey);
		if (!probe->Is_Valid()) {
			return;
		}
		entries = AssetManager::Entries(*probe);
		datastart = AssetManager::Data_Start(*probe);
		encrypted = AssetManager::Is_Encrypted(*probe);
	} catch (std::exception const & error) {
		DebugString("[Assets] %s is not a readable mix: %s\n", file.Path.c_str(), error.what());
	}
}


static void Index_Overrides(void)
{
	AssetManager::State & state = AssetManager::Data();
	state.OverridePaths.clear();

	for (char const * folder : _Folders) {
		std::error_code error;
		for (auto const & item : std::filesystem::directory_iterator(state.Root + folder, error)) {
			if (!item.is_regular_file(error)) {
				continue;
			}
			std::string path = item.path().string();
			state.OverridePaths.try_emplace(Remember(path.c_str()), path);
		}
	}
}


static void Learn_Name_File(std::string const & path)
{
	std::ifstream file(path);
	for (std::string line; std::getline(file, line);) {
		while (!line.empty() && std::isspace((unsigned char)line.back())) {
			line.pop_back();
		}
		Remember(line.c_str());
	}
}


static void Learn_Global_Database(std::string const & path)
{
	AssetManager::Blob const blob = AssetManager::Read_Disk(path);
	if (blob == nullptr) {
		return;
	}
	AssetDecode::Read_Global_Database(*blob, [](std::string_view name) {
		Remember(std::string(name).c_str());
	});
}


static std::vector<std::string> Search_Folders(void)
{
	std::vector<std::string> folders{ "." };
	if (char const * user = CDFileClass::User_Path(); user != nullptr && *user != '\0') {
		folders.emplace_back(user);
	}
	for (int index = 0; CDFileClass::Search_Path(index) != nullptr; index++) {
		folders.emplace_back(CDFileClass::Search_Path(index));
	}
	return(folders);
}


bool AssetManager::Reads_Folder(std::string const & folder)
{
	return(folder == "pak" || std::ranges::any_of(_Folders, [&](char const * name) { return(_stricmp(folder.c_str(), name) == 0); }));
}


// Notes whether a file on disk is a mix, and if so reads its directory. A .YRO is a mix that
// holds one map and the list that describes it, both named after the package.
static void Probe_If_Mix(AssetManager::DiskFile & file)
{
	bool const package = file.Name.ends_with(".YRO");
	file.IsMix = package || file.Name.ends_with(".MIX");
	if (!file.IsMix) {
		return;
	}
	if (package) {
		std::string const stem = file.Name.substr(0, file.Name.size() - 4);
		Remember((stem + ".MAP").c_str());
		Remember((stem + ".PKT").c_str());
	}
	Probe_Mix(file, file.Entries, file.DataStart, file.Encrypted);
	Learn_From(file, file.Entries);
}


// Lists the whole asset tree, including the folders the game does not look in.
static void Scan_Assets(void)
{
	AssetManager::State & state = AssetManager::Data();
	state.Assets.clear();
	state.AssetFolders.clear();

	std::filesystem::path root = std::filesystem::path(state.Root).lexically_normal();
	if (!root.has_filename()) {
		root = root.parent_path();
	}

	std::error_code error;
	std::filesystem::recursive_directory_iterator item(root, std::filesystem::directory_options::skip_permission_denied, error);
	for (; !error && item != std::filesystem::recursive_directory_iterator(); item.increment(error)) {
		std::error_code ignored;
		std::filesystem::path const relative = item->path().lexically_relative(root);
		if (item->is_directory(ignored)) {
			state.AssetFolders.push_back(relative.generic_string());
			continue;
		}
		if (!item->is_regular_file(ignored)) {
			continue;
		}

		AssetManager::DiskFile file;
		file.Folder = relative.parent_path().generic_string();
		file.Path = std::filesystem::absolute(item->path(), ignored).string();
		file.Name = Remember(file.Path.c_str());
		file.Size = item->file_size(ignored);
		Probe_If_Mix(file);
		state.Assets.push_back(std::move(file));
	}

	std::ranges::sort(state.AssetFolders);
	std::ranges::sort(state.Assets, {}, [](AssetManager::DiskFile const & file) { return(std::tie(file.Folder, file.Name)); });
}


void AssetManager::Rescan(void)
{
	State & state = Data();
	std::lock_guard lock(state.Lock);

	Index_Overrides();
	Learn_Pak_Names();
	Learn_Bank_Names();
	Learn_Name_File(state.Root + "names.txt");
	Learn_Global_Database(state.Root + "global mix database.dat");
	Scan_Assets();
	state.Disk.clear();

	std::unordered_map<std::string, bool> seen;
	for (std::string const & folder : Search_Folders()) {
		std::error_code error;
		std::string canonical = Key_Path(folder);
		if (!seen.try_emplace(canonical, true).second) {
			continue;
		}

		for (auto const & item : std::filesystem::directory_iterator(folder, error)) {
			if (!item.is_regular_file(error)) {
				continue;
			}

			DiskFile file;
			file.Folder = folder;
			file.Path = std::filesystem::absolute(item.path(), error).string();
			file.Name = Remember(file.Path.c_str());
			file.Size = item.file_size(error);
			Probe_If_Mix(file);
			state.Disk.push_back(std::move(file));
		}
	}

	for (MixFileClass const * mix : Mounted()) {
		Learn_From(*mix, Entries(*mix));
	}

	std::ranges::sort(state.Disk, {}, [](DiskFile const & file) { return(std::tie(file.Folder, file.Name)); });
}


//----------------------------------------------------------------------------
// Installation
//----------------------------------------------------------------------------

void AssetManager::Install(char const * root)
{
	State & state = Data();
	state.Root = root;

	std::error_code error;
	for (char const * folder : _Folders) {
		std::string path = state.Root + folder;
		std::filesystem::create_directories(path, error);
		CDFileClass::Add_Search_Drive(path.c_str());
	}
	Index_Overrides();

	// Mounted before anything is read, so that an early file can be overridden too.
	std::filesystem::create_directories(state.Root + "pak", error);
	PakStore::Report = [](char const * text) { DebugString("%s", text); };
	PakStore::Mount_Folder(state.Root + "pak");
	AssetHooks::ArtShape = ArtCatalog::Shape;

	AssetHooks::FileOpened = [](void const * file, char const * name, MixFileClass const * mix) {
		if (_Quiet) {
			return;
		}
		State & state = Data();
		std::lock_guard lock(state.Lock);
		AssetHooks::FileClosed(file);

		std::string key = Remember(name);
		Usage & usage = state.Used[key];
		usage.Live++;
		usage.Opens++;
		usage.Mix = mix;
		// Only a pak entry is in memory without a mix. The file layer reports CCFileClass alone.
		usage.Pak = (mix == nullptr && static_cast<CCFileClass const *>(file)->Is_Resident()) ? Pak_Serving(name) : std::string();
		state.OpenFiles[file] = std::move(key);
	};

	AssetHooks::FileClosed = [](void const * file) {
		State & state = Data();
		std::lock_guard lock(state.Lock);

		auto found = state.OpenFiles.find(file);
		if (found == state.OpenFiles.end()) {
			return;
		}
		state.Used[found->second].Live--;
		state.OpenFiles.erase(found);
	};

	AssetHooks::Override = [](char const * name) -> void const * {
		State & state = Data();
		std::lock_guard lock(state.Lock);

		std::string key = Key(name);
		auto loaded = state.Overrides.find(key);
		if (loaded == state.Overrides.end()) {
			auto path = state.OverridePaths.find(key);
			if (path == state.OverridePaths.end()) {
				return(nullptr);
			}
			Blob blob = Read_Disk(path->second);
			if (blob == nullptr || blob->empty()) {
				return(nullptr);
			}
			loaded = state.Overrides.emplace(key, std::move(blob)).first;
			DebugString("[Assets] %s is served from %s\n", key.c_str(), path->second.c_str());
		}

		Usage & usage = state.Used[key];
		usage.Pointers++;
		usage.Mix = nullptr;
		usage.Pak.clear();
		return(loaded->second->data());
	};

	AssetHooks::Retrieved = [](char const * name, MixFileClass const * mix) {
		State & state = Data();
		std::lock_guard lock(state.Lock);

		Usage & usage = state.Used[Remember(name)];
		usage.Pointers++;
		usage.Mix = mix;
		usage.Pak = (mix == nullptr) ? Pak_Serving(name) : std::string();
	};

	AssetHooks::MixMounted = [](MixFileClass const * mix) {
		if (_Quiet) {
			return;
		}
		State & state = Data();
		std::lock_guard lock(state.Lock);
		Remember(mix->Filename);

		MixRecord record;
		CDFileClass probe(mix->Filename);
		MixFileClass * parent = nullptr;
		std::error_code error;
		if (probe.Is_Available()) {
			record.Path = std::filesystem::absolute(probe.File_Name(), error).string();
		} else if (MixFileClass::Offset(mix->Filename, nullptr, &parent)) {
			record.Parent = parent->Filename;
		}
		state.Mixes[mix] = std::move(record);
	};

	AssetHooks::MixUnmounted = [](MixFileClass const * mix) {
		State & state = Data();
		std::lock_guard lock(state.Lock);

		state.Mixes.erase(mix);
		for (auto & [name, usage] : state.Used) {
			if (usage.Mix == mix) {
				usage.Mix = nullptr;
				usage.Pointers = 0;
			}
		}
	};

	AssetHooks::Retain = [](char const * name, char * data, int size) {
		State & state = Data();
		std::lock_guard lock(state.Lock);
		if (!state.Hold) {
			return(false);
		}
		state.Graveyard.push_back({ Key(name), std::unique_ptr<char[]>(data), size });
		return(true);
	};

	AssetHooks::Holding = [](void) { return(Data().Hold); };
}


void AssetManager::Mount_Extra_Mixes(void)
{
	std::error_code error;
	std::vector<std::string> names;
	for (auto const & item : std::filesystem::directory_iterator(Data().Root + "mix", error)) {
		std::string name = Key(item.path().string().c_str());
		if (name.ends_with(".MIX")) {
			names.push_back(std::move(name));
		}
	}
	std::ranges::sort(names);

	auto is_mounted = [](std::string const & name) {
		return(std::ranges::any_of(Mounted(), [&](MixFileClass const * mix) { return(Key(mix->Filename) == name); }));
	};

	// The mixes live until the program ends, and the last name is searched first.
	static std::vector<std::unique_ptr<MixFileClass>> * extra = new std::vector<std::unique_ptr<MixFileClass>>;
	for (std::string const & name : names) {
		if (is_mounted(name)) {
			continue;
		}
		auto mix = std::make_unique<MixFileClass>(name.c_str(), &FastKey);
		if (!mix->Is_Valid()) {
			continue;
		}
		mix->Cache();
		mix->Search_After(nullptr);
		DebugString("[Assets] Mounted %s\n", name.c_str());
		extra->push_back(std::move(mix));
	}
}
