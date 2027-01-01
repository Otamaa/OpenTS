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

#include "asset/assetdecode.h"
#include "asset/assetmap.h"
#include "animtype.h"
#include "audio/audiobag.h"
#include "audio/audiodecode.h"
#include "audio/audiodevice.h"
#include "audio/audiosample.h"
#include "audio/audioengine.h"
#include "dbgprint.h"
#include "gamedirs.h"
#include "drawerreport.h"
#include "assetexport.h"
#include "globals.h"
#include "mixfile.h"
#include "artcatalog.h"
#include "ccfile.h"
#include "pakfile.h"
#include "scenario.h"
#include "stringtable.h"
#include "theater.h"
#include "_theater.h"

#include <algorithm>
#include <tuple>
#include <atomic>
#include <cstdio>
#include <functional>
#include <map>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_memory_editor.h>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_ONLY_PNG
#define STBI_ONLY_TGA
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#include <stb_image.h>


struct AssetPreview
{
	std::string Name;
	std::string Source;				// The archive the bytes came from.
	bool Encrypted = false;			// That archive has an encrypted directory.
	std::string ExportStatus;
	AssetManager::Blob Bytes;		// A private copy, so a scenario load cannot invalidate it.
	std::vector<AssetDecode::Voxel> Voxels;
	std::string Choice;				// Empty selects the palette automatically.
	std::string PaletteTag;			// The palette and theater that Colors was built for.
	std::string PaletteNote;
	AssetManager::Blob Picked;		// Bytes of a palette chosen from the tree.
	std::string PickedName;
	AssetDecode::Palette Colors = AssetDecode::Grey_Palette();
	int Frame = 0;
	float Yaw = 0.8f;
	float Pitch = 0.9f;
	float Zoom = 2.0f;
	bool Hex = false;
	bool Dirty = false;
	AssetDecode::TmpSet Tiles;		// Empty unless the file is a tile set.
	int SubTile = -1;				// -1 shows the whole set.
	bool Extras = true;
	bool Depth = false;
	AssetDecode::Hva Motion;		// Of this file, or the one named like this voxel model.
	AssetManager::Blob Model;		// The voxel model the motion is shown on.
	int MotionFrame = 0;
	bool Playing = false;
	double NextFrame = 0.0;
	ImTextureData * Texture = nullptr;
	std::vector<ImTextureData *> Retiring;
};

// Preview sound has its own device, so the game's volume settings and its limit on
// clip length do not apply.
struct AssetPlayer
{
	std::unique_ptr<AudioDeviceClass> Device;
	std::vector<std::int16_t> Pcm;
	unsigned Channels = 1;
	unsigned Rate = 22050;
	std::atomic<size_t> Cursor{0};		// In samples.
	std::string Error;
};

static AssetPreview _View;
static AssetPlayer _Player;
static ImGuiTextFilter _Filter;


// The selected string table, read when it is selected.
struct AssetStrings
{
	StringTableClass Table;
	std::vector<StringTableClass::LabelType> Labels;
	std::vector<int> Shown;			// Indices into Labels that pass the filter.
	ImGuiTextFilter Filter;
	bool Readable = false;
};

static AssetStrings _Strings;


static bool Is_String_Table(std::string const & name)
{
	return(name.ends_with(".CSF"));
}


static void Filter_Strings(void)
{
	_Strings.Shown.clear();
	std::string searched;
	for (int index = 0; index < (int)_Strings.Labels.size(); index++) {
		StringTableClass::LabelType const & label = _Strings.Labels[index];

		// Searched as one string, so that an excluding filter covers all three.
		searched.assign(label.Name).append("\n").append(label.Text).append("\n").append(label.Speech);
		if (_Strings.Filter.PassFilter(searched.c_str())) {
			_Strings.Shown.push_back(index);
		}
	}
}


// The filter text is kept, so that the same search carries over to the next table.
static void Read_Strings(AssetManager::Blob const & bytes)
{
	_Strings.Table.Clear();
	_Strings.Readable = bytes != nullptr && _Strings.Table.Load(std::as_bytes(std::span(*bytes)), CSFRole::BASE);
	_Strings.Labels = _Strings.Table.Labels();
	Filter_Strings();
}


// The selected map, read when it is selected.
struct AssetMapView
{
	bool Selected = false;
	bool Text = false;		// Show the file's text instead of the picture.
	AssetMap Map;
};

static AssetMapView _Map;


// The selected sound bank, and the sample last picked from it.
struct AssetBank
{
	AudioBankClass Bank;
	AssetManager::Blob Data;		// The BAG file, whichever of the pair was selected.
	std::vector<AudioBankClass::InfoType> Samples;
	std::vector<int> Shown;			// Indices into Samples that pass the filter.
	ImGuiTextFilter Filter;
	std::string Picked;
	AssetManager::Blob Wave;
	char const * Problem = nullptr;
};

static AssetBank _Bank;


// Reads the file of the same archive or folder that goes with the selected one.
using SiblingReader = std::function<AssetManager::Blob(std::string const &)>;


static bool Is_Bank(std::string const & name)
{
	return(name.ends_with(".BAG") || name.ends_with(".IDX"));
}


// Gives the engine's bank reader a pair that is already in memory.
class PairReaderClass : public AudioAssetReaderClass
{
	public:
		PairReaderClass(AssetManager::Blob index, AssetManager::Blob data) : Index(std::move(index)), Data(std::move(data)) {}

		virtual bool Read(char const * filename, std::vector<uint8_t> & bytes) override
		{
			AssetManager::Blob const & file = std::string_view(filename).ends_with(".IDX") ? Index : Data;
			if (file == nullptr) {
				return(false);
			}
			bytes = *file;
			return(true);
		}

		virtual bool Read_Range(char const * filename, size_t offset, size_t size, std::vector<uint8_t> & bytes) override
		{
			AssetManager::Blob const & file = std::string_view(filename).ends_with(".IDX") ? Index : Data;
			if (file == nullptr || offset > file->size() || size > file->size() - offset) {
				return(false);
			}
			bytes.assign(file->begin() + offset, file->begin() + offset + size);
			return(true);
		}

	private:
		AssetManager::Blob Index;
		AssetManager::Blob Data;
};


static void Filter_Bank(void)
{
	_Bank.Shown.clear();
	for (int index = 0; index < (int)_Bank.Samples.size(); index++) {
		if (_Bank.Filter.PassFilter(_Bank.Samples[index].Name.c_str())) {
			_Bank.Shown.push_back(index);
		}
	}
}


static void Read_Bank(std::string const & name, AssetManager::Blob const & bytes, SiblingReader const & sibling)
{
	_Bank.Bank.Clear();
	_Bank.Data = nullptr;
	_Bank.Samples.clear();
	_Bank.Picked.clear();
	_Bank.Wave = nullptr;
	_Bank.Problem = nullptr;
	Filter_Bank();
	if (bytes == nullptr || !Is_Bank(name)) {
		return;
	}

	bool const is_index = name.ends_with(".IDX");
	std::string const other = name.substr(0, name.rfind('.')) + (is_index ? ".BAG" : ".IDX");
	AssetManager::Blob partner = sibling ? sibling(other) : nullptr;
	if (partner == nullptr) {
		partner = AssetManager::Peek(other.c_str());
	}
	if (partner == nullptr) {
		_Bank.Problem = is_index ? "The BAG file of the same name was not found." : "The IDX file of the same name was not found.";
		return;
	}

	AssetManager::Blob const & index = is_index ? bytes : partner;
	_Bank.Data = is_index ? partner : bytes;
	PairReaderClass reader(index, _Bank.Data);
	if (!AssetDecode::Has_Magic(*index, 0, "GABA") || !_Bank.Bank.Load("BANK", reader)) {
		_Bank.Problem = "The IDX file is not a sound bank index, or it is damaged.";
		return;
	}
	_Bank.Samples = _Bank.Bank.List();
	Filter_Bank();
}


//----------------------------------------------------------------------------
// Textures
//----------------------------------------------------------------------------

static void Retire_Texture(void)
{
	if (_View.Texture != nullptr) {
		_View.Retiring.push_back(_View.Texture);
		_View.Texture = nullptr;
	}
}


// Runs before anything is drawn, so no pending draw list still names a retiring texture.
static void Collect_Textures(void)
{
	std::erase_if(_View.Retiring, [](ImTextureData * texture) {
		if (texture->Status != ImTextureStatus_Destroyed) {
			texture->WantDestroyNextFrame = true;
			texture->Status = ImTextureStatus_WantDestroy;
			texture->UnusedFrames = 1;
			return(false);
		}
		ImGui::UnregisterUserTexture(texture);
		IM_DELETE(texture);
		return(true);
	});
}


static void Upload(AssetDecode::Picture const & picture)
{
	Retire_Texture();
	if (picture.Pixels.empty()) {
		return;
	}

	ImTextureData * texture = IM_NEW(ImTextureData)();
	texture->Create(ImTextureFormat_RGBA32, picture.Width, picture.Height);
	std::memcpy(texture->GetPixels(), picture.Pixels.data(), picture.Pixels.size() * 4);
	ImGui::RegisterUserTexture(texture);
	_View.Texture = texture;
}


//----------------------------------------------------------------------------
// Selection
//----------------------------------------------------------------------------

static void Stop_Preview_Audio(void)
{
	_Player.Device.reset();		// Closing joins the device thread before Pcm can change.
}


static bool Is_Aud(AssetDecode::View data)
{
	AUDHeaderType header;
	return(Aud_Read_Header(data.data(), data.size(), header) && Aud_Blob_Bytes(header) == data.size());
}


static bool Is_Audio(std::string const & name, AssetDecode::View data)
{
	// The content decides too, as a sound can carry any name.
	if ((AssetDecode::Has_Magic(data, 0, "RIFF") && AssetDecode::Has_Magic(data, 8, "WAVE")) || AssetDecode::Has_Magic(data, 0, "OggS")
			|| AssetDecode::Has_Magic(data, 0, "fLaC") || AssetDecode::Has_Magic(data, 0, "ID3")) {
		return(true);
	}

	static char const * const extensions[] = { ".AUD", ".WAV", ".OGG", ".MP3", ".FLAC" };
	return(Is_Aud(data) || std::ranges::any_of(extensions, [&](char const * extension) { return(name.ends_with(extension)); }));
}


static bool Decode_Audio(AssetDecode::View data)
{
	static unsigned const MAX_FRAMES = 32u * 1024u * 1024u;
	AudioPcmFormat format{};

	AUDHeaderType header;
	if (Aud_Read_Header(data.data(), data.size(), header)) {
		unsigned const capacity = std::min(Aud_Frame_Capacity(header), MAX_FRAMES);
		_Player.Pcm.assign((size_t)capacity * Aud_Channels(header), 0);
		unsigned const frames = Aud_Decode(data.data(), data.size(), _Player.Pcm.data(), capacity, format);
		_Player.Pcm.resize((size_t)frames * format.Channels);
	} else if (!Audio_Decode_Other(data.data(), data.size(), _Player.Pcm, format)) {
		return(false);
	}

	_Player.Channels = format.Channels;
	_Player.Rate = format.Rate;
	return(!_Player.Pcm.empty());
}


static void Play_Preview(AssetManager::Bytes const & bytes)
{
	Stop_Preview_Audio();
	_Player.Error.clear();
	_Player.Cursor = 0;
	if (!Decode_Audio(bytes)) {
		_Player.Error = "The audio could not be decoded.";
		return;
	}

	auto render = [](void *, float * output, unsigned frames) {
		size_t const wanted = (size_t)frames * _Player.Channels;
		size_t const at = _Player.Cursor.load();
		size_t const count = std::min(wanted, _Player.Pcm.size() - std::min(at, _Player.Pcm.size()));
		for (size_t i = 0; i < count; i++) {
			output[i] = _Player.Pcm[at + i] / 32768.0f;
		}
		std::fill(output + count, output + wanted, 0.0f);
		_Player.Cursor = at + count;
	};

	_Player.Device = Audio_Create_Miniaudio_Device();
	if (_Player.Device == nullptr || !_Player.Device->Open(_Player.Rate, _Player.Channels, render, nullptr) || !_Player.Device->Start()) {
		Stop_Preview_Audio();
		_Player.Error = "No audio output device could be opened.";
	}
}


static bool Has_Loose_Copy(std::string const & key);
static std::string Sniffed_Name(std::int32_t crc, AssetManager::Blob const & bytes);

// The archive a lookup by name reads from, following the file system's order.
static std::string Source_Of(std::string const & name, bool & encrypted)
{
	encrypted = false;

	if (Has_Loose_Copy(name)) {
		return("Loose");
	}
	if (int const pak = PakStore::Source_Of(name.c_str()); pak >= 0) {
		return(AssetManager::Key(PakStore::Archives()[pak].Name.c_str()));
	}
	MixFileClass * mix = nullptr;
	if (MixFileClass::Offset(name.c_str(), nullptr, &mix) && mix != nullptr) {
		encrypted = AssetManager::Is_Encrypted(*mix);
		return(AssetManager::Key(AssetManager::Mix_Name(*mix)));
	}
	return("Other");
}


static void Export(std::string const & source, std::string const & name, AssetManager::Bytes const & bytes)
{
	auto const written = Export_Asset(Data_Directory(), source, name, bytes);
	_View.ExportStatus = written ? "Saved " + written->string() : written.error();
	DebugString("Asset export: %s\n", _View.ExportStatus.c_str());
}


static void Export_All(std::string const & source, std::vector<AssetManager::Entry> const & entries,
	std::function<AssetManager::Blob(AssetManager::Entry const &)> const & read)
{
	int saved = 0;
	for (AssetManager::Entry const & entry : entries) {
		AssetManager::Blob const bytes = read(entry);
		if (bytes == nullptr) {
			continue;
		}
		std::string name = AssetManager::Name_Of(entry.Crc);
		if (name.empty()) {
			name = Sniffed_Name(entry.Crc, bytes);
		}
		if (Export_Asset(Data_Directory(), source, name, *bytes)) {
			saved++;
		}
	}
	_View.ExportStatus = "Saved " + std::to_string(saved) + " of " + std::to_string(entries.size()) + " files to Exports/" + source;
	DebugString("Asset export: %s\n", _View.ExportStatus.c_str());
}


// Rebuilds the voxel cloud for the motion frame being shown.
static void Pose_Model(void)
{
	if (_View.Model != nullptr) {
		_View.Voxels = AssetDecode::Vxl_Points(*_View.Model, _View.Motion.Frames > 0 ? &_View.Motion : nullptr, _View.MotionFrame);
		_View.Dirty = true;
	}
}


// An empty source means the bytes were found by name.
static void Select(std::string const & name, AssetManager::Blob bytes, std::string source = std::string(), bool encrypted = false,
	SiblingReader const & sibling = {})
{
	Stop_Preview_Audio();
	Retire_Texture();
	_View.Name = name;
	_View.Source = source.empty() ? Source_Of(name, encrypted) : std::move(source);
	_View.Encrypted = encrypted;
	_View.Bytes = std::move(bytes);
	_View.Voxels.clear();
	_View.Frame = 0;
	_View.Hex = (name.ends_with(".BIN") || name.ends_with(".DAT")) && (_View.Bytes == nullptr || !Is_Audio(name, *_View.Bytes));
	_View.Dirty = true;
	_View.Tiles = {};
	_View.SubTile = -1;
	_View.Motion = {};
	_View.Model = nullptr;
	_View.MotionFrame = 0;
	_View.Playing = false;
	_Player.Error.clear();
	Read_Bank(name, _View.Bytes, sibling);
	_Map.Selected = _View.Bytes != nullptr && AssetMap::Is_Map(name, *_View.Bytes);
	_Map.Map = _Map.Selected ? AssetMap::Read(*_View.Bytes) : AssetMap();
	if (_View.Bytes == nullptr) {
		return;
	}

	// A model and its motion share a name. The other one is found by the game's search order.
	std::string const stem = name.substr(0, name.rfind('.'));
	if (name.ends_with(".VXL")) {
		_View.Model = _View.Bytes;
		if (AssetManager::Blob const motion = AssetManager::Peek((stem + ".HVA").c_str()); motion != nullptr) {
			AssetDecode::Hva_Parse(*motion, _View.Motion);
		}
	} else if (name.ends_with(".HVA")) {
		AssetDecode::Hva_Parse(*_View.Bytes, _View.Motion);
		_View.Model = AssetManager::Peek((stem + ".VXL").c_str());
	} else {
		AssetDecode::Tmp_Parse(*_View.Bytes, _View.Tiles);
	}
	Pose_Model();
	Read_Strings(Is_String_Table(name) ? _View.Bytes : nullptr);
}


static TheaterClass const & Current_Theater(void)
{
	return(TheaterClass::As_Reference(Scen != nullptr ? Scen->Theater : (TheaterType)0));
}


// The palette the game would most likely draw this asset with.
static std::string Auto_Palette(std::string const & name)
{
	std::string const suffix = AssetManager::Key(Current_Theater().Suffix.c_str());
	
	// A tile set's extension names the theater whose tile palette draws it.
	if (!_View.Tiles.Tiles.empty()) {
		for (auto & theater : Theaters) {
			const std::string _the = std::string(".") + theater->Suffix.c_str();
			if (name.ends_with(_the)) return (std::string("ISO") + theater->Suffix.c_str() + std::string(".PAL"));		
		}
		
		return("ISO" + suffix + ".PAL");
	}

	if (name.find("ICON") != std::string::npos) {
		return("CAMEO.PAL");
	}
	if (name.starts_with("MOUSE")) {
		return("MOUSEPAL.PAL");
	}
	if (name.ends_with("." + suffix)) {
		return("ISO" + suffix + ".PAL");
	}

	std::string const stem = name.substr(0, name.find('.'));
	for (int i = 0; i < AnimTypes.Count(); i++) {
		if (AssetManager::Key(AnimTypes[i]->Name()) == stem) {
			return("ANIM.PAL");
		}
	}
	return("UNIT" + suffix + ".PAL");
}


static std::string Wanted_Palette(void)
{
	return(_View.Choice.empty() ? Auto_Palette(_View.Name) : _View.Choice);
}


// Reloads the colors when the asset, the choice or the theater calls for others.
static void Update_Palette(void)
{
	std::string const wanted = Wanted_Palette();
	std::string const tag = wanted + "|" + Current_Theater().Name();
	if (tag == _View.PaletteTag) {
		return;
	}
	_View.PaletteTag = tag;
	_View.Dirty = true;

	AssetManager::Blob bytes = (wanted == _View.PickedName) ? _View.Picked : AssetManager::Peek(wanted.c_str());
	bool const usable = bytes != nullptr && bytes->size() >= 768;
	_View.Colors = usable ? AssetDecode::Make_Palette(*bytes) : AssetDecode::Grey_Palette();
	_View.PaletteNote = usable ? "" : wanted + " is not available, showing grey.";
}


static void Use_Palette(std::string const & name, AssetManager::Blob const & bytes)
{
	_View.Choice = name;
	_View.PickedName = name;
	_View.Picked = bytes;
	_View.PaletteTag.clear();
}


// Lists the palettes the game has loaded so far.
static void Draw_Palette_Combo(void)
{
	std::string const label = _View.Choice.empty() ? "Auto (" + Auto_Palette(_View.Name) + ")" : _View.Choice;
	if (!ImGui::BeginCombo("Palette", label.c_str())) {
		return;
	}

	auto option = [](std::string const & shown, std::string const & choice) {
		if (ImGui::Selectable(shown.c_str(), _View.Choice == choice)) {
			_View.Choice = choice;
			_View.PaletteTag.clear();
		}
	};

	std::vector<std::string> names;
	for (auto const & [name, usage] : AssetManager::Data().Used) {
		if (name.ends_with(".PAL")) {
			names.push_back(name);
		}
	}
	if (!_View.PickedName.empty() && std::ranges::find(names, _View.PickedName) == names.end()) {
		names.push_back(_View.PickedName);
	}
	std::ranges::sort(names);

	option("Auto", "");
	ImGui::Separator();
	for (std::string const & name : names) {
		option(name, name);
	}
	ImGui::EndCombo();
}


static AssetDecode::Picture Decode_Image(AssetDecode::View data)
{
	int width = 0, height = 0, channels = 0;
	if (!stbi_info_from_memory(data.data(), (int)data.size(), &width, &height, &channels)
		|| !AssetDecode::Fits(width, height)) {
		return{};
	}

	unsigned char * pixels = stbi_load_from_memory(data.data(), (int)data.size(), &width, &height, &channels, 4);
	if (pixels == nullptr) {
		return{};
	}

	AssetDecode::Picture picture{ width, height, std::vector<std::uint32_t>((size_t)width * height) };
	std::memcpy(picture.Pixels.data(), pixels, picture.Pixels.size() * 4);
	stbi_image_free(pixels);
	return(picture);
}


static AssetDecode::Picture Decode_Selection(void)
{
	AssetDecode::View data(*_View.Bytes);
	if (_View.Name.ends_with(".PCX")) {
		return(AssetDecode::Pcx(data));
	}
	if (!_View.Voxels.empty()) {
		return(AssetDecode::Vxl(_View.Voxels, _View.Colors, _View.Yaw, _View.Pitch, 384));
	}
	if (AssetDecode::Shp_Frames(data) > 0) {
		return(AssetDecode::Shp(data, _View.Frame, _View.Colors));
	}
	if (!_View.Tiles.Tiles.empty()) {
		return(AssetDecode::Tmp(data, _View.Colors, _View.SubTile, _View.Extras, _View.Depth));
	}
	return(Decode_Image(data));
}


//----------------------------------------------------------------------------
// Preview panel
//----------------------------------------------------------------------------

static bool Is_Text(std::string const & name)
{
	static char const * const extensions[] = { ".INI", ".JSON", ".TXT", ".MAP", ".MPR", ".YRM", ".SED", ".PKT", ".RML", ".RCSS", ".BAT" };
	return(std::ranges::any_of(extensions, [&](char const * extension) { return(name.ends_with(extension)); }));
}


static void Draw_Text(void)
{
	ImGui::BeginChild("text", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
	char const * begin = (char const *)_View.Bytes->data();
	ImGui::TextUnformatted(begin, begin + _View.Bytes->size());
	ImGui::EndChild();
}


static void Draw_Map(void)
{
	AssetMap const & map = _Map.Map;
	auto line = [](char const * label, std::string const & value) {
		if (!value.empty()) {
			ImGui::Text("%s: %s", label, value.c_str());
		}
	};
	line("Name", map.Name);
	line("Author", map.Author);
	line("Theater", map.Theater);
	line("Size", map.Size);
	if (map.Starts > 0) {
		ImGui::Text("Start positions: %d", map.Starts);
	}
	ImGui::Checkbox("Text", &_Map.Text);
	if (_Map.Text) {
		Draw_Text();
		return;
	}

	if (map.Problem != nullptr) {
		ImGui::TextUnformatted(map.Problem);
		return;
	}
	if (map.Preview.Pixels.empty()) {
		ImGui::TextUnformatted("This map stores no preview picture.");
		return;
	}
	if (_View.Dirty) {
		Upload(map.Preview);
		_View.Dirty = false;
	}
	if (_View.Texture == nullptr) {
		return;
	}
	ImGui::SliderFloat("Zoom", &_View.Zoom, 0.25f, 8.0f);
	ImGui::BeginChild("picture", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
	ImGui::Image(_View.Texture->GetTexRef(), ImVec2(_View.Texture->Width * _View.Zoom, _View.Texture->Height * _View.Zoom));
	ImGui::EndChild();
}


static char const * Language_Name(CSFLanguage language)
{
	static char const * const names[] = { "English (US)", "English (UK)", "German", "French", "Spanish",
		"Italian", "Japanese", "Jabberwockie", "Korean", "Chinese" };
	int const index = static_cast<int>(language);
	return(index >= 0 && index < (int)std::size(names) ? names[index] : "unknown");
}


// Text on one row, with its line breaks written out so that every row is the same height.
static void Draw_String_Cell(char const * text)
{
	std::string line;
	for (char const * letter = text; *letter != '\0'; letter++) {
		if (*letter == '\n') {
			line += "\\n";
		} else if (*letter == '\t') {
			line += "\\t";
		} else if (*letter != '\r') {
			line += *letter;
		}
	}
	ImGui::TextUnformatted(line.c_str());

	if (*text != '\0' && ImGui::BeginItemTooltip()) {
		ImGui::PushTextWrapPos(ImGui::GetFontSize() * 30.0f);
		ImGui::TextUnformatted(text);
		ImGui::PopTextWrapPos();
		ImGui::EndTooltip();
	}
}


static void Draw_String_Table(void)
{
	if (!_Strings.Readable) {
		ImGui::TextUnformatted("The game cannot read this string table. Tick Hex to see the bytes.");
		return;
	}

	std::optional<CSFLanguage> const language = _Strings.Table.Get_Language();
	ImGui::TextDisabled("%d of %d labels, %s", (int)_Strings.Shown.size(), (int)_Strings.Labels.size(),
		language ? Language_Name(*language) : "every language");
	if (_Strings.Filter.Draw("Search", 220.0f)) {
		Filter_Strings();
	}

	bool const spoken = std::ranges::any_of(_Strings.Labels, [](StringTableClass::LabelType const & label) {
		return(*label.Speech != '\0');
	});

	ImGuiTableFlags const flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable
		| ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY;
	if (!ImGui::BeginTable("strings", spoken ? 3 : 2, flags)) {
		return;
	}

	float const em = ImGui::GetFontSize();
	ImGui::TableSetupScrollFreeze(1, 1);
	ImGui::TableSetupColumn("Label", ImGuiTableColumnFlags_WidthFixed, em * 14.0f);
	ImGui::TableSetupColumn("Text", ImGuiTableColumnFlags_WidthFixed, em * 30.0f);
	if (spoken) {
		ImGui::TableSetupColumn("Speech", ImGuiTableColumnFlags_WidthFixed, em * 8.0f);
	}
	ImGui::TableHeadersRow();

	ImGuiListClipper clipper;
	clipper.Begin((int)_Strings.Shown.size());
	while (clipper.Step()) {
		for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; row++) {
			StringTableClass::LabelType const & label = _Strings.Labels[_Strings.Shown[row]];
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(label.Name);
			ImGui::TableNextColumn();
			Draw_String_Cell(label.Text);
			if (spoken) {
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(label.Speech);
			}
		}
	}
	ImGui::EndTable();
}


static void Draw_Palette(void)
{
	AssetDecode::Palette palette = AssetDecode::Make_Palette(*_View.Bytes);
	if (ImGui::Button("Use as preview palette")) {
		Use_Palette(_View.Name, _View.Bytes);
	}

	ImVec2 origin = ImGui::GetCursorScreenPos();
	float const cell = ImGui::GetFontSize();
	for (int i = 0; i < 256; i++) {
		ImVec2 at(origin.x + (i % 16) * cell, origin.y + (i / 16) * cell);
		ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + cell - 1, at.y + cell - 1), palette[i]);
	}
	ImGui::Dummy(ImVec2(cell * 16, cell * 16));
}


static void Draw_Playback(void)
{
	if (!_Player.Error.empty()) {
		ImGui::TextUnformatted(_Player.Error.c_str());
		return;
	}
	if (_Player.Device == nullptr) {
		return;
	}

	float const second = (float)_Player.Rate * _Player.Channels;
	float const at = _Player.Cursor.load() / second;
	float const length = _Player.Pcm.size() / second;
	ImGui::ProgressBar(length > 0.0f ? at / length : 0.0f);
	ImGui::Text("%.1f / %.1f s, %u Hz, %u channel(s)", at, length, _Player.Rate, _Player.Channels);
}


static void Draw_Audio(void)
{
	std::string const format = AssetDecode::Wave_Format(*_View.Bytes);
	if (!format.empty()) {
		ImGui::TextDisabled("%s", format.c_str());
	}
	if (ImGui::Button("Play")) {
		Play_Preview(*_View.Bytes);
	}
	ImGui::SameLine();
	if (ImGui::Button("Stop")) {
		Stop_Preview_Audio();
	}
	Draw_Playback();
}


static void Play_Bank_Sample(std::string const & name)
{
	_Bank.Picked = name;
	auto wave = std::make_shared<AssetManager::Bytes>();
	PairReaderClass reader(nullptr, _Bank.Data);
	if (!_Bank.Bank.Read_Wave(name.c_str(), reader, *wave)) {
		Stop_Preview_Audio();
		_Bank.Wave = nullptr;
		_Player.Error = "The sample lies outside the BAG file or has a format that is not supported.";
		return;
	}
	_Bank.Wave = std::move(wave);
	Play_Preview(*_Bank.Wave);
}


static void Draw_Sound_Bank(void)
{
	if (_Bank.Problem != nullptr) {
		ImGui::TextWrapped("%s Tick Hex to see the bytes.", _Bank.Problem);
		return;
	}

	ImGui::TextDisabled("%d of %d samples. Click one to play it.", (int)_Bank.Shown.size(), (int)_Bank.Samples.size());
	if (_Bank.Filter.Draw("Search", 220.0f)) {
		Filter_Bank();
	}
	if (ImGui::Button("Stop")) {
		Stop_Preview_Audio();
	}
	if (!_Bank.Picked.empty()) {
		ImGui::SameLine();
		ImGui::TextUnformatted(_Bank.Picked.c_str());
	}
	Draw_Playback();

	ImGuiTableFlags const flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY;
	if (!ImGui::BeginTable("samples", 5, flags)) {
		return;
	}
	ImGui::TableSetupScrollFreeze(0, 1);
	ImGui::TableSetupColumn("Sample");
	ImGui::TableSetupColumn("Format");
	ImGui::TableSetupColumn("Hz");
	ImGui::TableSetupColumn("Channels");
	ImGui::TableSetupColumn("Bytes");
	ImGui::TableHeadersRow();

	ImGuiListClipper clipper;
	clipper.Begin((int)_Bank.Shown.size());
	while (clipper.Step()) {
		for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; row++) {
			AudioBankClass::InfoType const & sample = _Bank.Samples[_Bank.Shown[row]];
			ImGui::TableNextRow();
			ImGui::TableNextColumn();
			ImGui::PushID(row);
			if (ImGui::Selectable(sample.Name.c_str(), _Bank.Picked == sample.Name, ImGuiSelectableFlags_SpanAllColumns)) {
				Play_Bank_Sample(sample.Name);
			}
			ImGui::PopID();
			ImGui::TableNextColumn();
			ImGui::TextUnformatted(sample.Format);
			ImGui::TableNextColumn();
			ImGui::Text("%u", (unsigned)sample.Rate);
			ImGui::TableNextColumn();
			ImGui::Text("%u", sample.Channels);
			ImGui::TableNextColumn();
			ImGui::Text("%u", (unsigned)sample.Size);
		}
	}
	ImGui::EndTable();
}


static void Draw_Picture_Controls(void)
{
	int frames = AssetDecode::Shp_Frames(*_View.Bytes);
	if (frames > 1) {
		_View.Dirty |= ImGui::SliderInt("Frame", &_View.Frame, 0, frames - 1);
	}
	if (!_View.Voxels.empty()) {
		_View.Dirty |= ImGui::SliderFloat("Yaw", &_View.Yaw, -3.15f, 3.15f);
		_View.Dirty |= ImGui::SliderFloat("Pitch", &_View.Pitch, 0.0f, 1.57f);
		ImGui::Text("%zu voxels", _View.Voxels.size());
	}
	if (!_View.Tiles.Tiles.empty()) {
		AssetDecode::TmpSet const & set = _View.Tiles;
		ImGui::Text("Tile set %d x %d, %d x %d pixels each", set.Columns, set.Rows, set.Width, set.Height);
		_View.Dirty |= ImGui::SliderInt("Sub-tile", &_View.SubTile, -1, (int)set.Tiles.size() - 1, _View.SubTile < 0 ? "all" : "%d");
		_View.Dirty |= ImGui::Checkbox("Extra images", &_View.Extras);
		ImGui::SameLine();
		_View.Dirty |= ImGui::Checkbox("Depth", &_View.Depth);
		if (_View.SubTile >= 0 && _View.SubTile < (int)set.Tiles.size()) {
			AssetDecode::TmpTile const & tile = set.Tiles[_View.SubTile];
			if (tile.Present) {
				ImGui::Text("Height %d, land type %d, ramp type %d", tile.Level, tile.LandType, tile.RampType);
			} else {
				ImGui::TextDisabled("This sub-tile is empty.");
			}
		}
	}
	if (frames > 0 || !_View.Voxels.empty() || !_View.Tiles.Tiles.empty()) {
		Draw_Palette_Combo();
		Update_Palette();
		if (!_View.PaletteNote.empty()) {
			ImGui::TextDisabled("%s", _View.PaletteNote.c_str());
		}
	}
	ImGui::SliderFloat("Zoom", &_View.Zoom, 0.25f, 8.0f);
}


static void Draw_Picture(void)
{
	Draw_Picture_Controls();
	if (_View.Dirty) {
		Upload(Decode_Selection());
		_View.Dirty = false;
	}
	if (_View.Texture == nullptr) {
		ImGui::TextUnformatted("No picture decoder for this file; see Hex.");
		return;
	}

	ImGui::BeginChild("picture", ImVec2(0, 0), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
	ImGui::Image(_View.Texture->GetTexRef(), ImVec2(_View.Texture->Width * _View.Zoom, _View.Texture->Height * _View.Zoom));
	ImGui::EndChild();
}


static void Draw_Motion(void)
{
	AssetDecode::Hva const & motion = _View.Motion;
	if (motion.Frames <= 0) {
		ImGui::TextUnformatted("This is not a readable HVA; see Hex.");
		return;
	}
	ImGui::Text("%d frames, %zu sections", motion.Frames, motion.Sections.size());

	bool changed = ImGui::SliderInt("Motion frame", &_View.MotionFrame, 0, motion.Frames - 1);
	ImGui::Checkbox("Play", &_View.Playing);
	if (_View.Playing && motion.Frames > 1 && ImGui::GetTime() >= _View.NextFrame) {
		_View.MotionFrame = (_View.MotionFrame + 1) % motion.Frames;
		_View.NextFrame = ImGui::GetTime() + 0.1;
		changed = true;
	}
	if (changed) {
		Pose_Model();
	}

	if (ImGui::CollapsingHeader("Transforms")) {
		for (int section = 0; section < (int)motion.Sections.size(); section++) {
			std::array<float, 12> const & m = motion.Matrix(_View.MotionFrame, section);
			ImGui::SeparatorText(motion.Sections[section].c_str());
			for (int row = 0; row < 3; row++) {
				ImGui::Text("%10.4f %10.4f %10.4f %10.4f", m[row * 4], m[row * 4 + 1], m[row * 4 + 2], m[row * 4 + 3]);
			}
		}
	}
}


static void Draw_Encrypted_Mark(void)
{
	ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.2f, 1.0f), "ENCRYPTED");
	ImGui::SetItemTooltip("The mix directory is encrypted on disk. The files inside are stored as they are.");
}


static void Draw_Preview(void)
{
	if (!_View.ExportStatus.empty()) {
		ImGui::TextWrapped("%s", _View.ExportStatus.c_str());
	}
	if (_View.Name.empty()) {
		ImGui::TextDisabled("Select an asset to preview it.");
		return;
	}
	ImGui::TextUnformatted(_View.Name.c_str());
	if (!_View.Source.empty()) {
		ImGui::TextDisabled("from %s", _View.Source.c_str());
		if (_View.Encrypted) {
			ImGui::SameLine();
			Draw_Encrypted_Mark();
		}
	}
	if (_View.Bytes == nullptr) {
		ImGui::TextUnformatted("The file could not be read.");
		return;
	}
	ImGui::SameLine();
	ImGui::TextDisabled("%zu bytes", _View.Bytes->size());
	ImGui::SameLine();
	ImGui::Checkbox("Hex", &_View.Hex);
	ImGui::SameLine();
	if (ImGui::Button("Export")) {
		Export(_View.Source, _View.Name, *_View.Bytes);
	}

	if (_View.Hex) {
		static MemoryEditor editor;
		editor.ReadOnly = true;
		editor.DrawContents((void *)_View.Bytes->data(), _View.Bytes->size());
	} else if (_View.Name.ends_with(".PAL") && _View.Bytes->size() >= 768) {
		Draw_Palette();
	} else if (_View.Name.ends_with(".HVA")) {
		Draw_Motion();
		if (!_View.Voxels.empty()) {
			Draw_Picture();
		} else {
			ImGui::TextDisabled("No voxel model of the same name was found to show it on.");
		}
	} else if (!_View.Tiles.Tiles.empty()) {
		Draw_Picture();
	} else if (Is_Bank(_View.Name)) {
		Draw_Sound_Bank();
	} else if (Is_Audio(_View.Name, *_View.Bytes)) {
		Draw_Audio();
	} else if (_Map.Selected) {
		Draw_Map();
	} else if (Is_String_Table(_View.Name)) {
		Draw_String_Table();
	} else if (Is_Text(_View.Name)) {
		Draw_Text();
	} else {
		if (_View.Name.ends_with(".VXL") && _View.Motion.Frames > 0) {
			Draw_Motion();
		}
		Draw_Picture();
	}
}


//----------------------------------------------------------------------------
// Tree
//----------------------------------------------------------------------------

static std::string Sniffed_Name(std::int32_t crc, AssetManager::Blob const & bytes)
{
	char name[32];
	char const * extension = "BIN";
	if (bytes != nullptr) {
		// An AUD file has no signature, so its header is checked first.
		extension = Is_Aud(*bytes) ? "AUD" : AssetDecode::Sniff(*bytes);
	}
	std::snprintf(name, sizeof(name), "#%08X.%s", (unsigned)crc, extension);
	return(name);
}

// Detection results, so that an unknown entry is read once and not every frame.
using SniffKey = std::tuple<std::string, std::int32_t, int, int>;	// Source, CRC, offset, size.
static std::map<SniffKey, std::string> _Sniffed;


static std::string const & Unknown_Name(std::string const & source, AssetManager::Entry const & entry,
	std::function<AssetManager::Blob(AssetManager::Entry const &)> const & read)
{
	auto const [found, added] = _Sniffed.try_emplace(SniffKey(source, entry.Crc, entry.Offset, entry.Size));
	if (added) {
		found->second = Sniffed_Name(entry.Crc, read(entry));
	}
	return(found->second);
}


// Draws the in-use marker of an asset. A null mix and empty pak stand for a loose file.
static void Draw_Marker(std::string const & key, MixFileClass const * mix, std::string const & pak = std::string())
{
	AssetManager::State & state = AssetManager::Data();
	auto found = state.Used.find(key);
	if (found == state.Used.end() || found->second.Mix != mix || found->second.Pak != pak) {
		return;
	}

	AssetManager::Usage const & usage = found->second;
	long refs = 0;
	if (auto loaded = state.Loaded.find(key); loaded != state.Loaded.end()) {
		if (AssetManager::Blob blob = loaded->second.lock(); blob != nullptr) {
			// Neither this temporary nor the held copy is a user.
			refs = blob.use_count() - 1 - (long)std::ranges::count(state.Held, blob);
		}
	}

	bool const active = usage.Live > 0 || refs > 0 || usage.Pointers > 0;
	ImGui::SameLine();
	ImGui::TextColored(active ? ImVec4(0.3f, 1.0f, 0.3f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f),
		"[open %d | held %ld | requests %u | reads %u]", usage.Live, refs, usage.Pointers, usage.Opens);
}


static void Draw_Entries(std::vector<AssetManager::Entry> const & entries, MixFileClass const * mix,
	std::string const & source, bool encrypted, std::function<AssetManager::Blob(AssetManager::Entry const &)> const & read)
{
	if (ImGui::SmallButton("Export all")) {
		Export_All(source, entries, read);
	}

	std::vector<std::pair<std::string, AssetManager::Entry const *>> rows;
	for (AssetManager::Entry const & entry : entries) {
		std::string name = AssetManager::Name_Of(entry.Crc);
		if (name.empty()) {
			name = Unknown_Name(source, entry, read);
		}
		if (_Filter.PassFilter(name.c_str())) {
			rows.emplace_back(std::move(name), &entry);
		}
	}
	std::ranges::sort(rows, {}, [](auto const & row) -> std::string const & { return(row.first); });

	ImGuiListClipper clipper;
	clipper.Begin((int)rows.size());
	while (clipper.Step()) {
		for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
			auto const & [name, entry] = rows[i];
			ImGui::PushID(entry->Crc);
			if (ImGui::Selectable(name.c_str(), _View.Name == name, ImGuiSelectableFlags_AllowOverlap, ImVec2(ImGui::CalcTextSize(name.c_str()).x, 0))) {
				Select(name, read(*entry), source, encrypted, [&](std::string const & other) {
					auto const found = std::ranges::find(entries, AssetManager::Crc(other), &AssetManager::Entry::Crc);
					return(found != entries.end() ? read(*found) : nullptr);
				});
			}
			if (mix != nullptr) {
				Draw_Marker(name, mix);
			}
			ImGui::PopID();
		}
	}
}


// Two mixes may share a name; the one the game has mounted is told apart by its full path.
static void Draw_Mix_Status(AssetManager::DiskFile const & file)
{
	bool same_name = false;
	for (auto const & [mix, record] : AssetManager::Data().Mixes) {
		if (AssetManager::Key(AssetManager::Mix_Name(*mix)) != file.Name) {
			continue;
		}
		same_name = true;
		if (_stricmp(record.Path.c_str(), file.Path.c_str()) == 0) {
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(0.3f, 1.0f, 0.3f, 1.0f), "MOUNTED");
			return;
		}
	}
	ImGui::SameLine();
	if (same_name) {
		ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "another copy is mounted");
	} else {
		ImGui::TextDisabled("not mounted");
	}
}


static void Draw_Disk_File(AssetManager::DiskFile const & file)
{
	if (file.IsMix) {
		bool open = ImGui::TreeNodeEx(file.Name.c_str(), ImGuiTreeNodeFlags_SpanLabelWidth);
		Draw_Mix_Status(file);
		if (file.Encrypted) {
			ImGui::SameLine();
			Draw_Encrypted_Mark();
		}
		if (open) {
			Draw_Entries(file.Entries, nullptr, file.Name, file.Encrypted, [&](AssetManager::Entry const & entry) { return(AssetManager::Read_Entry(file, entry)); });
			ImGui::TreePop();
		}
		return;
	}

	if (!_Filter.PassFilter(file.Name.c_str())) {
		return;
	}
	if (ImGui::Selectable(file.Name.c_str(), _View.Name == file.Name, ImGuiSelectableFlags_AllowOverlap, ImVec2(ImGui::CalcTextSize(file.Name.c_str()).x, 0))) {
		Select(file.Name, AssetManager::Read_Disk(file.Path), "Loose", false, [&](std::string const & other) {
			std::filesystem::path path(file.Path);
			path.replace_filename(other);
			return(AssetManager::Read_Disk(path.string()));
		});
	}
	Draw_Marker(file.Name, nullptr);
}


// One folder of the asset tree: its subfolders, then its files.
static void Draw_Asset_Folder(std::string const & folder)
{
	AssetManager::State const & state = AssetManager::Data();

	for (std::string const & child : state.AssetFolders) {
		size_t const slash = child.rfind('/');
		if ((slash == std::string::npos ? std::string() : child.substr(0, slash)) != folder) {
			continue;
		}
		if (ImGui::TreeNode(child.c_str(), "%s", child.c_str() + (slash == std::string::npos ? 0 : slash + 1))) {
			Draw_Asset_Folder(child);
			ImGui::TreePop();
		}
	}

	for (size_t index = 0; index < state.Assets.size(); index++) {
		AssetManager::DiskFile const & file = state.Assets[index];
		if (file.Folder != folder || (!file.IsMix && !_Filter.PassFilter(file.Name.c_str()))) {
			continue;
		}
		ImGui::PushID((int)index);
		bool const used = AssetManager::Reads_Folder(folder) || (folder.empty() && file.Name == "NAMES.TXT");
		if (!used) {
			ImGui::TextDisabled("(not read)");
			ImGui::SetItemTooltip("The game does not look in this folder. Move the file to one of the asset folders.");
			ImGui::SameLine();
		}
		Draw_Disk_File(file);
		ImGui::PopID();
	}
}


static void Draw_Assets(void)
{
	std::string const & root = AssetManager::Data().Root;
	ImGui::TextWrapped("%s", root.c_str());
	if (ImGui::SmallButton("Copy path")) {
		ImGui::SetClipboardText(root.c_str());
	}
	ImGuiPlatformIO const & platform = ImGui::GetPlatformIO();
	if (platform.Platform_OpenInShellFn != nullptr) {
		ImGui::SameLine();
		if (ImGui::SmallButton("Open folder")) {
			platform.Platform_OpenInShellFn(ImGui::GetCurrentContext(), root.c_str());
		}
	}
	Draw_Asset_Folder(std::string());
}


static void Draw_Folders(void)
{
	std::vector<AssetManager::DiskFile> const & disk = AssetManager::Data().Disk;
	for (size_t first = 0; first < disk.size();) {
		size_t last = first;
		while (last < disk.size() && disk[last].Folder == disk[first].Folder) {
			last++;
		}

		if (ImGui::TreeNode(disk[first].Folder.c_str())) {
			for (size_t i = first; i < last; i++) {
				ImGui::PushID((int)i);
				Draw_Disk_File(disk[i]);
				ImGui::PopID();
			}
			ImGui::TreePop();
		}
		first = last;
	}
}


static void Draw_Mounted(void)
{
	int order = 0;
	for (MixFileClass const * mix : AssetManager::Mounted()) {
		auto record = AssetManager::Data().Mixes.find(mix);
		std::string from;
		if (record != AssetManager::Data().Mixes.end()) {
			from = record->second.Path.empty() ? record->second.Parent : record->second.Path;
		}
		if (from.empty()) {
			from = "an unknown place";
		}

		ImGui::PushID(mix);
		bool open = ImGui::TreeNodeEx("mix", ImGuiTreeNodeFlags_SpanLabelWidth, "%d. %s", ++order, AssetManager::Mix_Name(*mix));
		ImGui::SetItemTooltip("From %s", from.c_str());
		ImGui::SameLine();
		ImGui::TextDisabled("%s, %d KB", AssetManager::Is_Resident(*mix) ? "in memory" : "read from disk", AssetManager::Data_Size(*mix) / 1024);
		Draw_Marker(AssetManager::Key(AssetManager::Mix_Name(*mix)), nullptr);
		if (AssetManager::Is_Encrypted(*mix)) {
			ImGui::SameLine();
			Draw_Encrypted_Mark();
		}
		if (open) {
			Draw_Entries(AssetManager::Entries(*mix), mix, AssetManager::Key(AssetManager::Mix_Name(*mix)), AssetManager::Is_Encrypted(*mix), [&](AssetManager::Entry const & entry) { return(AssetManager::Read_Entry(*mix, entry)); });
			ImGui::TreePop();
		}
		ImGui::PopID();
	}
}


//----------------------------------------------------------------------------
// Pak archives
//----------------------------------------------------------------------------

// True when a plain file on disk has the name, which beats any pak.
static bool Has_Loose_Copy(std::string const & key)
{
	AssetManager::State const & state = AssetManager::Data();
	if (state.OverridePaths.contains(key)) {
		return(true);
	}
	return(std::ranges::any_of(state.Disk, [&](AssetManager::DiskFile const & file) { return(file.Name == key); }));
}


// Says whether this copy is the one the game gets, and what it replaces.
static void Draw_Pak_Status(int archive, std::string const & key)
{
	ImGui::SameLine();
	if (Has_Loose_Copy(key)) {
		ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "a loose file wins");
		return;
	}

	int const source = PakStore::Source_Of(key.c_str());
	if (source != archive) {
		ImGui::TextColored(ImVec4(1.0f, 0.6f, 0.2f, 1.0f), "%s wins", PakStore::Archives()[source].Name.c_str());
		return;
	}

	MixFileClass * mix = nullptr;
	if (MixFileClass::Offset(key.c_str(), nullptr, &mix)) {
		ImGui::TextDisabled("replaces %s", mix->Filename);
	}
}


static void Select_Pak_File(int archive, PakFileStruct const & file)
{
	auto bytes = std::make_shared<AssetManager::Bytes>();
	if (PakStore::Read(archive, file, *bytes)) {
		Select(file.Key, std::move(bytes), AssetManager::Key(PakStore::Archives()[archive].Name.c_str()), false, [&](std::string const & other) {
			AssetManager::Blob found;
			for (PakFileStruct const & candidate : PakStore::Archives()[archive].Files) {
				auto data = std::make_shared<AssetManager::Bytes>();
				if (candidate.Key == other && PakStore::Read(archive, candidate, *data)) {
					found = std::move(data);
					break;
				}
			}
			return(found);
		});
	}
}


static void Draw_Pak_Files(int archive)
{
	PakInfoStruct const & pak = PakStore::Archives()[archive];

	std::vector<PakFileStruct const *> rows;
	for (PakFileStruct const & file : pak.Files) {
		if (_Filter.PassFilter(file.Key.c_str())) {
			rows.push_back(&file);
		}
	}

	ImGuiListClipper clipper;
	clipper.Begin((int)rows.size());
	while (clipper.Step()) {
		for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
			PakFileStruct const & file = *rows[i];
			ImGui::PushID((int)file.Index);
			if (ImGui::Selectable(file.Key.c_str(), _View.Name == file.Key, ImGuiSelectableFlags_AllowOverlap, ImVec2(ImGui::CalcTextSize(file.Key.c_str()).x, 0))) {
				Select_Pak_File(archive, file);
			}
			ImGui::SetItemTooltip("%s, %d bytes", file.Path.c_str(), file.Size);
			Draw_Pak_Status(archive, file.Key);
			Draw_Marker(file.Key, nullptr, pak.Name);
			ImGui::PopID();
		}
	}
}


// Newest first, which is the search order.
static void Draw_Paks(void)
{
	std::vector<PakInfoStruct> const & paks = PakStore::Archives();
	if (paks.empty()) {
		ImGui::TextDisabled("No .otspak in assets/pak.");
		return;
	}

	for (int archive = (int)paks.size() - 1; archive >= 0; archive--) {
		PakInfoStruct const & pak = paks[archive];
		ImGui::PushID(archive);
		std::string const version = pak.Version.empty() ? "no version" : "version " + pak.Version;
		bool const open = ImGui::TreeNodeEx("pak", ImGuiTreeNodeFlags_SpanLabelWidth, "%s, %s (%zu)", pak.Name.c_str(), version.c_str(), pak.Files.size());
		ImGui::SetItemTooltip("From %s", pak.Path.c_str());
		if (open) {
			Draw_Pak_Files(archive);
			ImGui::TreePop();
		}
		ImGui::PopID();
	}
}


//----------------------------------------------------------------------------
// Built art
//----------------------------------------------------------------------------
static std::string Kilobytes(std::size_t bytes)
{
	char text[32];
	std::snprintf(text, sizeof(text), "%.1f KB", (double)bytes / 1024.0);
	return(text);
}


// What the built art and the unpacked pak files cost, by kind and by source.
static void Draw_Art_Totals(std::vector<ArtReportStruct> const & reports)
{
	std::size_t shapes = 0;
	std::size_t pictures = 0;
	std::map<std::string, std::size_t> sources;

	for (ArtReportStruct const & report : reports) {
		(report.IsShape ? shapes : pictures) += report.Bytes;
		if (report.Bytes > 0) {
			sources[report.Source] += report.Bytes;
		}
	}

	ImGui::Text("Shapes %s, held pictures %s", Kilobytes(shapes).c_str(), Kilobytes(pictures).c_str());
	for (auto const & [source, bytes] : sources) {
		ImGui::BulletText("built from %s: %s", source.c_str(), Kilobytes(bytes).c_str());
	}

	std::vector<PakInfoStruct> const & paks = PakStore::Archives();
	for (int archive = 0; archive < (int)paks.size(); archive++) {
		ImGui::BulletText("unpacked from %s: %s", paks[archive].Name.c_str(), Kilobytes(PakStore::Cached_Bytes(archive)).c_str());
	}
}


// A built shape previews as it is drawn. A picture previews from its file.
static void Select_Art(ArtReportStruct const & report)
{
	if (report.IsShape) {
		Select(report.Name, std::make_shared<AssetManager::Bytes>(ArtCatalog::Shape_Data(report.Name)));
		return;
	}

	CCFileClass file(report.Name.c_str());
	auto bytes = std::make_shared<AssetManager::Bytes>();
	if (file.Open(FileClass::READ)) {
		bytes->resize((std::size_t)file.Size());
		file.Read(bytes->data(), (int)bytes->size());
		file.Close();
	}
	Select(report.Name, std::move(bytes));
}


static void Draw_Art_Row(ArtReportStruct const & report)
{
	if (ImGui::Selectable(report.Name.c_str(), _View.Name == report.Name, ImGuiSelectableFlags_AllowOverlap, ImVec2(ImGui::CalcTextSize(report.Name.c_str()).x, 0))) {
		Select_Art(report);
	}
	if (!report.Source.empty()) {
		ImGui::SameLine();
		ImGui::TextDisabled("%s", report.Source.c_str());
	}

	ImGui::Indent();
	if (!report.Reason.empty()) {
		ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), "failed: %s", report.Reason.c_str());
	} else if (report.IsShape) {
		ImGui::TextDisabled("ShapeSet, %d frames, %dx%d, %s, kept until exit", report.Frames, report.Width, report.Height, Kilobytes(report.Bytes).c_str());
	} else {
		ImGui::TextDisabled("Surface, %dx%d, %d bit, %s, %ld users", report.Width, report.Height, report.Bits, Kilobytes(report.Bytes).c_str(), report.Users);
	}
	ImGui::Unindent();
}


static void Draw_Art(void)
{
	std::vector<ArtReportStruct> const reports = ArtCatalog::Report();
	Draw_Art_Totals(reports);
	ImGui::Separator();

	if (reports.empty()) {
		ImGui::TextDisabled("No art is held. Pictures are listed only while something shows them.");
		return;
	}

	for (ArtReportStruct const & report : reports) {
		if (!_Filter.PassFilter(report.Name.c_str())) {
			continue;
		}
		ImGui::PushID(report.Name.c_str());
		ImGui::PushID(report.IsShape ? 1 : 0);
		Draw_Art_Row(report);
		ImGui::PopID();
		ImGui::PopID();
	}
}


static char const * Category(std::string const & name)
{
	static constexpr std::pair<char const *, char const *> const table[] = {
		{".SHP", "Shapes"}, {".VXL", "Voxels"}, {".HVA", "Voxel animations"}, {".PAL", "Palettes"},
		{".AUD", "Audio"}, {".WAV", "Audio"}, {".OGG", "Audio"}, {".BAG", "Audio"}, {".IDX", "Audio"}, {".VQA", "Movies"},
		{".PCX", "Images"}, {".PNG", "Images"}, {".TGA", "Images"}, {".INI", "Rules and settings"},
		{".MAP", "Maps"}, {".MPR", "Maps"}, {".YRM", "Maps"}, {".SED", "Maps"}, {".PKT", "Maps"},
		{".YRO", "Map packages"}, {".MIX", "Mix archives"}, {".FNT", "Fonts"},
		{".RML", "UI"}, {".RCSS", "UI"}, {".CSF", "String tables"}
	};

	for (auto const & [extension, category] : table) {
		if (name.ends_with(extension)) {
			return(category);
		}
	}

	for (auto & theater : Theaters) {
		const std::string _the = std::string(".") + theater->Suffix.c_str();
		if (name.ends_with(_the)) return "Theater art";		
	}

	return("Other");
}


static void Draw_In_Use_Row(std::string const & name)
{
	AssetManager::State & state = AssetManager::Data();
	if (ImGui::Selectable(name.c_str(), _View.Name == name, ImGuiSelectableFlags_AllowOverlap, ImVec2(ImGui::CalcTextSize(name.c_str()).x, 0))) {
		auto over = state.Overrides.find(name);
		Select(name, over != state.Overrides.end() ? over->second : AssetManager::Peek(name.c_str()));
	}
	Draw_Marker(name, state.Used[name].Mix, state.Used[name].Pak);
}


// Category, then the archive the asset came from, then the assets.
static void Draw_In_Use(void)
{
	std::map<std::string, std::map<std::string, std::vector<std::string>>> groups;
	for (auto const & [name, usage] : AssetManager::Data().Used) {
		if (!_Filter.PassFilter(name.c_str())) {
			continue;
		}
		std::string source = usage.Mix != nullptr ? AssetManager::Mix_Name(*usage.Mix) : "Loose or unloaded";
		if (usage.Mix != nullptr && AssetManager::Is_Encrypted(*usage.Mix)) {
			source += " [encrypted]";
		}
		if (!usage.Pak.empty()) {
			source = usage.Pak;
		}
		groups[Category(name)][source].push_back(name);
	}

	for (auto & [category, sources] : groups) {
		size_t total = 0;
		for (auto const & [source, names] : sources) {
			total += names.size();
		}

		if (_Filter.IsActive()) {
			ImGui::SetNextItemOpen(true);
		}
		if (!ImGui::TreeNode(category.c_str(), "%s (%zu)", category.c_str(), total)) {
			continue;
		}
		for (auto & [source, names] : sources) {
			if (_Filter.IsActive()) {
				ImGui::SetNextItemOpen(true);
			}
			if (ImGui::TreeNode(source.c_str(), "%s (%zu)", source.c_str(), names.size())) {
				std::ranges::sort(names);
				for (std::string const & name : names) {
					Draw_In_Use_Row(name);
				}
				ImGui::TreePop();
			}
		}
		ImGui::TreePop();
	}
}


static void Draw_Retained(void)
{
	size_t total = 0;
	for (AssetManager::Retained const & item : AssetManager::Data().Graveyard) {
		ImGui::Text("%s, %d KB (unloaded by the game, kept)", item.Name.c_str(), item.Size / 1024);
		total += (size_t)item.Size;
	}
	ImGui::Text("Total kept: %zu KB", total / 1024);
}


static void Set_Hold(bool hold)
{
	AssetManager::State & state = AssetManager::Data();
	state.Hold = hold;
	if (!hold) {
		return;		// What is already kept stays until the program ends.
	}
	for (auto const & [name, weak] : state.Loaded) {
		if (AssetManager::Blob blob = weak.lock(); blob != nullptr && std::ranges::find(state.Held, blob) == state.Held.end()) {
			state.Held.push_back(std::move(blob));
		}
	}
}


static void Draw_Help(void)
{
	if (ImGui::Button("Help")) {
		ImGui::OpenPopup("help");
	}
	ImGui::SetNextWindowSize(ImVec2(520.0f, 0.0f));
	if (!ImGui::BeginPopup("help")) {
		return;
	}

	auto section = [](char const * title, std::initializer_list<char const *> lines) {
		ImGui::SeparatorText(title);
		for (char const * line : lines) {
			ImGui::Bullet();
			ImGui::TextWrapped("%s", line);
		}
	};
	section("Usage marker (green: in use or requested, grey: idle)", {
		"open: file handles open on it right now.",
		"held: holders of a copy loaded through AssetManager::Load.",
		"requests: times the game asked for its memory address. All callers share one block. The count only goes up and resets when the mix unloads.",
		"reads: times it was opened as a file."
	});
	section("Mix status", {
		"MOUNTED: the game is using this copy.",
		"another copy is mounted: a mix with this name is in use, from a different path.",
		"not mounted: the game is not using it.",
		"in memory / read from disk: whether the whole mix is cached."
	});
	section("Kept tab", {
		"Data the game unloaded that was kept because the checkbox was on."
	});
	ImGui::EndPopup();
}


static void Draw_Toolbar(void)
{
	bool hold = AssetManager::Data().Hold;
	if (ImGui::Checkbox("Keep unloaded assets in memory", &hold)) {
		Set_Hold(hold);
	}
	ImGui::SetItemTooltip("Applies to unloads from now on. A 32 bit build can run out of address space.");
	ImGui::SameLine();
	if (ImGui::Button("Rescan")) {
		_Sniffed.clear();
		AssetManager::Rescan();
	}
	ImGui::SameLine();
	Draw_Help();
	_Filter.Draw("Filter", 220.0f);
}


//----------------------------------------------------------------------------
// Sound banks
//----------------------------------------------------------------------------

static void Select_Bank_Sample(std::string const & name, std::string const & bank)
{
	auto wave = std::make_shared<AssetManager::Bytes>();
	bool const read = AudioEngine.Read_Bank_Wave(name.c_str(), *wave);
	Select(name + ".WAV", read ? std::move(wave) : nullptr, bank);
}


static void Draw_Bank_Row(AudioBankClass::InfoType const & sample)
{
	if (ImGui::Selectable(sample.Name.c_str(), _View.Name == sample.Name + ".WAV")) {
		Select_Bank_Sample(sample.Name, sample.Bank);
	}
	ImGui::SetItemTooltip("%s, %s, %u Hz, %u channel(s), %u bytes",
		sample.Bank.c_str(), sample.Format, sample.Rate, sample.Channels, sample.Size);
}


static void Draw_File_Cache_Totals(void)
{
	AudioFileCacheClass const * files = AudioEngine.File_Cache();
	if (files != nullptr) {
		ImGui::TextDisabled("File cache: %u entries, %zu KB", files->Count(), files->Bytes() / 1024);
	}
}


static void Draw_Banks(void)
{
	Draw_File_Cache_Totals();

	std::vector<AudioBankClass::InfoType> rows = AudioEngine.Samples().Bank().List();
	if (rows.empty()) {
		ImGui::TextDisabled("No sound bank is loaded.");
		return;
	}
	std::erase_if(rows, [](AudioBankClass::InfoType const & sample) { return(!_Filter.PassFilter(sample.Name.c_str())); });

	ImGuiListClipper clipper;
	clipper.Begin((int)rows.size());
	while (clipper.Step()) {
		for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
			Draw_Bank_Row(rows[i]);
		}
	}
}

//----------------------------------------------------------------------------
// Convert
//----------------------------------------------------------------------------
static std::string Drawer_Title(DrawerRecord const & record)
{
	if (!record.Users.empty()) {
		return(record.Users);
	}
	if (record.Owner == "tile drawers") {
		return("tile " + std::to_string(record.Red) + "/" + std::to_string(record.Green) + "/" + std::to_string(record.Blue));
	}
	return("(no named user)");
}


static std::string Drawer_Details(DrawerRecord const & record)
{
	std::string text = "owner: " + record.Owner + ", holders: " + std::to_string(record.Holders);
	text += "\nart palette: ";
	text += record.ArtID == PaletteID::NONE ? std::string("theater or unmanaged") : "stored #" + std::to_string(static_cast<unsigned>(record.ArtID));
	text += "\nbytes per pixel: " + std::to_string(record.BytesPerPixel) + ", intensity levels: " + std::to_string(record.Levels);
	text += "\ntranslation table: " + Kilobytes(record.TableBytes) + ", blitters: " + (record.Blitters ? "built" : "not built yet");
	if (record.Lit) {
		text += "\ntint R/G/B: " + std::to_string(record.Red) + "/" + std::to_string(record.Green) + "/" + std::to_string(record.Blue);
		text += std::string(", ion lighting: ") + (record.IonLighting ? "on" : "off");
		text += "\ntinted colors: " + std::to_string(record.TintedColors) + ", cell references: " + std::to_string(record.CellReferences);
	}
	return(text);
}


static void Draw_Swatch(PaletteClass const & palette)
{
	ImVec2 const origin = ImGui::GetCursorScreenPos();
	float const cell = ImGui::GetFontSize() * 0.6f;
	for (int index = 0; index < PaletteClass::COLOR_COUNT; index++) {
		RGBClass const & color = palette[index];
		ImVec2 const at(origin.x + (index % 16) * cell, origin.y + (index / 16) * cell);
		ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + cell - 1, at.y + cell - 1),
				IM_COL32(color.Get_Red(), color.Get_Green(), color.Get_Blue(), 255));
	}
	ImGui::Dummy(ImVec2(cell * 16, cell * 16));
}


static void Draw_Converters(void)
{
	std::vector<DrawerRecord> const records = Collect_Drawer_Records();

	if (ImGui::Button("Copy list")) {
		std::string report;
		for (DrawerRecord const & record : records) {
			report += std::string(record.Lit ? "LightConvert " : "Convert ") + Drawer_Title(record) + "\n" + Drawer_Details(record) + "\n\n";
		}
		ImGui::SetClipboardText(report.c_str());
	}

	for (bool const lit : {false, true}) {
		int count = 0;
		std::size_t bytes = 0;
		for (DrawerRecord const & record : records) {
			if (record.Lit == lit) {
				count++;
				bytes += record.TableBytes;
			}
		}

		std::string const heading = std::string(lit ? "Light converters" : "Converters") + " (" + std::to_string(count) + ", " +
				Kilobytes(bytes) + " of tables)###" + (lit ? "light" : "plain");
		if (!ImGui::CollapsingHeader(heading.c_str(), ImGuiTreeNodeFlags_DefaultOpen)) {
			continue;
		}

		for (DrawerRecord const & record : records) {
			std::string const title = Drawer_Title(record);
			if (record.Lit != lit || !_Filter.PassFilter(title.c_str())) {
				continue;
			}
			if (ImGui::TreeNode(record.Address, "%s", title.c_str())) {
				ImGui::TextUnformatted(Drawer_Details(record).c_str());
				if (record.Art != nullptr) {
					Draw_Swatch(*record.Art);
				}
				ImGui::TreePop();
			}
		}
	}
}


static void Draw_Tabs(void)
{
	if (!ImGui::BeginTabBar("views")) {
		return;
	}

	auto tab = [](char const * label, void (*draw)(void)) {
		if (ImGui::BeginTabItem(label)) {
			ImGui::BeginChild("list", ImVec2(0, 0), 0, ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_AlwaysVerticalScrollbar);
			draw();
			ImGui::EndChild();
			ImGui::EndTabItem();
		}
	};
	tab("Assets", Draw_Assets);
	tab("Folders", Draw_Folders);
	tab("Mounted mixes", Draw_Mounted);
	tab("Paks", Draw_Paks);
	tab("Sound banks", Draw_Banks);
	tab("Art", Draw_Art);
	tab("In use", Draw_In_Use);
	tab("Kept", Draw_Retained);
	tab("Converters", Draw_Converters);
	ImGui::EndTabBar();
}


//----------------------------------------------------------------------------
// Entry points
//----------------------------------------------------------------------------

void AssetManager::Draw(bool * open)
{
	static bool scanned = false;
	Collect_Textures();
	if (!scanned) {
		scanned = true;
		Rescan();
	}

	ImGui::SetNextWindowPos(ImVec2(48.0f, 48.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(900.0f, 560.0f), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin("Asset manager", open)) {
		ImGui::End();
		return;
	}

	std::lock_guard lock(Data().Lock);
	Draw_Toolbar();

	ImGui::BeginChild("tree", ImVec2(ImGui::GetContentRegionAvail().x * 0.55f, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX);
	Draw_Tabs();
	ImGui::EndChild();
	ImGui::SameLine();
	ImGui::BeginChild("preview", ImVec2(0, 0), ImGuiChildFlags_Borders);
	Draw_Preview();
	ImGui::EndChild();

	ImGui::End();

	if (!*open) {
		Stop_Preview_Audio();
	}
}


// Call after the renderer has destroyed its textures and before the context goes.
void AssetManager::Release_UI(void)
{
	Stop_Preview_Audio();
	Retire_Texture();
	for (ImTextureData * texture : _View.Retiring) {
		ImGui::UnregisterUserTexture(texture);
		IM_DELETE(texture);
	}
	_View.Retiring.clear();
	_View.Bytes.reset();
	_View.Name.clear();
}
