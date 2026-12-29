#include "pakfile.h"
#include "asset/assetdecode.h"
#include "pakmanifest.h"
#include "pakrecord.h"
#include "pngart.h"

#include <doctest/doctest.h>
#include <miniz/miniz.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <utility>
#include <vector>


using FileList = std::vector<std::pair<std::string, std::string>>;


static std::filesystem::path Fresh_Folder(char const * name)
{
	std::filesystem::path const folder = std::filesystem::temp_directory_path() / name;
	std::filesystem::remove_all(folder);
	std::filesystem::create_directories(folder);
	return(folder);
}


static void Write_Pak(std::filesystem::path const & path, FileList const & files)
{
	mz_zip_archive zip = {};
	REQUIRE(mz_zip_writer_init_file(&zip, path.string().c_str(), 0));
	for (auto const & [name, text] : files) {
		REQUIRE(mz_zip_writer_add_mem(&zip, name.c_str(), text.data(), text.size(), MZ_DEFAULT_COMPRESSION));
	}
	REQUIRE(mz_zip_writer_finalize_archive(&zip));
	mz_zip_writer_end(&zip);
}


static std::string Read(char const * name)
{
	void const * data = nullptr;
	int size = 0;
	if (!PakStore::Find(name, &data, &size)) {
		return("<none>");
	}
	return(std::string(static_cast<char const *>(data), size));
}


TEST_CASE("names ignore folders and case, and a later pak wins")
{
	std::filesystem::path const folder = Fresh_Folder("opents_pak_order");
	Write_Pak(folder / "b.otspak", {{"RULES.INI", "from b"}});
	Write_Pak(folder / "a.otspak", {{"ini/rules.ini", "from a"}, {"shapes/Only.shp", "only a"}, {"empty.txt", ""}});
	Write_Pak(folder / "ignored.zip", {{"other.txt", "zip"}});

	CHECK(PakStore::Mount_Folder(folder.string()) == 2);
	CHECK(Read("Rules.Ini") == "from b");
	CHECK(Read("ONLY.SHP") == "only a");
	CHECK(Read("empty.txt") == "");
	CHECK(Read("other.txt") == "<none>");
	CHECK_FALSE(PakStore::Contains("missing.shp"));
	PakStore::Unmount_All();
}


TEST_CASE("a pointer stays the same between calls")
{
	std::filesystem::path const folder = Fresh_Folder("opents_pak_pointer");
	Write_Pak(folder / "a.otspak", {{"big.bin", std::string(100000, 'x')}});
	REQUIRE(PakStore::Mount_Folder(folder.string()) == 1);

	void const * first = nullptr;
	void const * second = nullptr;
	int size = 0;
	REQUIRE(PakStore::Find("big.bin", &first, &size));
	REQUIRE(PakStore::Find("BIG.BIN", &second, &size));
	CHECK(first == second);
	CHECK(size == 100000);
	PakStore::Unmount_All();
}


TEST_CASE("junk, nested mixes and macOS shadow files are left out")
{
	std::filesystem::path const folder = Fresh_Folder("opents_pak_junk");
	std::ofstream(folder / "broken.otspak") << "this is not a zip";
	Write_Pak(folder / "good.otspak", {{"extra.mix", "m"}, {"__MACOSX/a.shp", "junk"}, {"x/._b.shp", "junk"}, {"c.shp", "c"}});

	CHECK(PakStore::Mount_Folder(folder.string()) == 1);
	CHECK_FALSE(PakStore::Contains("extra.mix"));
	CHECK_FALSE(PakStore::Contains("a.shp"));
	CHECK_FALSE(PakStore::Contains("._b.shp"));
	CHECK(Read("c.shp") == "c");
	PakStore::Unmount_All();
}


TEST_CASE("listing keeps shadowed copies readable")
{
	std::filesystem::path const folder = Fresh_Folder("opents_pak_list");
	Write_Pak(folder / "a.otspak", {{"art/one.shp", "old"}});
	Write_Pak(folder / "b.otspak", {{"one.shp", "new"}});
	REQUIRE(PakStore::Mount_Folder(folder.string()) == 2);

	std::vector<PakInfoStruct> const & paks = PakStore::Archives();
	REQUIRE(paks.size() == 2);
	CHECK(paks[0].Name == "a.otspak");
	CHECK(paks[0].Files[0].Path == "art/one.shp");
	CHECK(PakStore::Source_Of("ONE.SHP") == 1);
	CHECK(PakStore::Source_Of("two.shp") == -1);

	std::vector<unsigned char> bytes;
	REQUIRE(PakStore::Read(0, paks[0].Files[0], bytes));
	CHECK(std::string(bytes.begin(), bytes.end()) == "old");
	CHECK_FALSE(PakStore::Read(5, paks[0].Files[0], bytes));
	PakStore::Unmount_All();
}


static bool Parses(std::string const & text, std::string & version)
{
	PakManifestStruct manifest;
	std::string reason;
	bool const ok = PakManifestStruct::Parse(text, manifest, reason);
	version = manifest.Version;
	return(ok);
}


TEST_CASE("the manifest takes a version and ignores what it does not know")
{
	std::string version;
	CHECK(Parses("{\"version\":\"1.0\"}", version));
	CHECK(version == "1.0");
	CHECK(Parses("\xEF\xBB\xBF {\n \"x\": [1, -2.5e+3, {\"version\": \"no\"}, null, true], \"version\": \"2\\u00e9\" }\n", version));
	CHECK(version == "2\xC3\xA9");
}


TEST_CASE("a bad manifest is refused")
{
	std::string version;
	for (char const * text : {"", "[]", "{", "{}", "{\"version\":2}", "{\"version\":\"\"}", "{\"version\":\"1\",}",
			"{\"version\":\"1\"} x", "{\"a\":01,\"version\":\"1\"}", "{\"version\":\"1\\q\"}", "{\"version\":\"1\\"}) {
		CHECK_FALSE(Parses(text, version));
	}
	CHECK_FALSE(Parses("{\"a\":" + std::string(100000, '['), version));
}


TEST_CASE("mounting reads the root manifest and does not serve it")
{
	std::filesystem::path const folder = Fresh_Folder("opents_pak_meta");
	Write_Pak(folder / "a.otspak", {{"otspak.json", "{\"version\":\"3.1\"}"}, {"x.shp", "x"}});
	Write_Pak(folder / "b.otspak", {{"OTSPAK.JSON", "broken"}, {"sub/otspak.json", "plain file"}});
	REQUIRE(PakStore::Mount_Folder(folder.string()) == 2);

	CHECK(PakStore::Archives()[0].Version == "3.1");
	CHECK(PakStore::Archives()[0].Files.size() == 1);
	CHECK(PakStore::Archives()[1].Version.empty());
	CHECK(Read("otspak.json") == "plain file");
	PakStore::Unmount_All();
}


//----------------------------------------------------------------------------
// PNG art
//----------------------------------------------------------------------------
static void Add_Chunk(std::string & png, char const * type, std::string const & data)
{
	auto put = [&](unsigned long value) {
		for (int shift = 24; shift >= 0; shift -= 8) {
			png += static_cast<char>((value >> shift) & 0xFF);
		}
	};
	std::string const body = type + data;
	put(static_cast<unsigned long>(data.size()));
	png += body;
	put(mz_crc32(MZ_CRC32_INIT, reinterpret_cast<unsigned char const *>(body.data()), body.size()));
}


// Unfiltered rows. Colour type 3 takes a palette where entry n is (n, n, n).
static std::string Make_Png(int width, int height, int colour, std::vector<unsigned char> const & pixels)
{
	std::string header(13, '\0');
	header[3] = static_cast<char>(width);
	header[7] = static_cast<char>(height);
	header[8] = 8;
	header[9] = static_cast<char>(colour);

	std::size_t const row = pixels.size() / height;
	std::string raw;
	for (int y = 0; y < height; y++) {
		raw += '\0';
		raw.append(reinterpret_cast<char const *>(pixels.data()) + y * row, row);
	}

	mz_ulong length = mz_compressBound(static_cast<mz_ulong>(raw.size()));
	std::string packed(length, '\0');
	mz_compress(reinterpret_cast<unsigned char *>(packed.data()), &length, reinterpret_cast<unsigned char const *>(raw.data()), static_cast<mz_ulong>(raw.size()));
	packed.resize(length);

	std::string png = "\x89PNG\r\n\x1a\n";
	Add_Chunk(png, "IHDR", header);
	if (colour == 3) {
		std::string palette;
		for (int index = 0; index < 256; index++) {
			palette.append(3, static_cast<char>(index));
		}
		Add_Chunk(png, "PLTE", palette);
	}
	Add_Chunk(png, "IDAT", packed);
	Add_Chunk(png, "IEND", "");
	return(png);
}


static AssetDecode::Palette Index_Palette(void)
{
	AssetDecode::Palette palette = {};
	for (std::uint32_t index = 0; index < 256; index++) {
		palette[index] = 0xFF000000u | index;
	}
	return(palette);
}


// Stands in for the game's file layer.
static std::map<std::string, std::string> Art_Files;


static bool Read_Art(char const * name, std::vector<std::uint8_t> & bytes)
{
	auto const found = Art_Files.find(name);
	if (found == Art_Files.end()) {
		return(false);
	}
	bytes.assign(found->second.begin(), found->second.end());
	return(true);
}


static int Frames_Of(char const * stem)
{
	std::vector<std::uint8_t> shp;
	std::string reason;
	if (!PngArt::Shape_From_Files(stem, Read_Art, shp, reason)) {
		return(0);
	}
	return(AssetDecode::Shp_Frames(shp));
}


TEST_CASE("an art request is recognised by its PNG name")
{
	CHECK(PngArt::Stem("myicon.png") == "MYICON");
	CHECK(PngArt::Stem("MYICON.PNG.SHP") == "MYICON");
	CHECK(PngArt::Stem("gapowr.png.tem") == "GAPOWR");
	CHECK(PngArt::Stem("E1.SHP").empty());
	CHECK(PngArt::Stem("A.PNGX").empty());
	CHECK(PngArt::Stem(nullptr).empty());
}


TEST_CASE("numbered frames come before a single PNG")
{
	std::string const one = Make_Png(2, 2, 3, {1, 2, 3, 4});
	Art_Files = {{"E1_0000.PNG", one}, {"E1_0001.PNG", one}, {"E1.PNG", one}, {"ICON.PNG", one}, {"BAD_0000.PNG", "junk"}};

	CHECK(Frames_Of("E1") == 2);
	CHECK(Frames_Of("ICON") == 1);
	CHECK(Frames_Of("BAD") == 0);
	CHECK(Frames_Of("NONE") == 0);
}


TEST_CASE("RGBA keeps its alpha and frames keep their indices")
{
	std::vector<unsigned char> const rgba = {10, 20, 30, 0, 40, 50, 60, 128};
	std::string const png = Make_Png(2, 1, 6, rgba);

	PngImageStruct image;
	std::string reason;
	REQUIRE(PngArt::Decode(std::span(reinterpret_cast<std::uint8_t const *>(png.data()), png.size()), image, reason));
	CHECK(image.Pixels == std::vector<std::uint8_t>{10, 20, 30, 40, 50, 60});
	CHECK(image.Alpha == std::vector<std::uint8_t>{0, 128});

	std::vector<unsigned char> const indices = {0, 16, 200, 255};
	Art_Files = {{"A.PNG", Make_Png(2, 2, 3, indices)}};
	std::vector<std::uint8_t> shp;
	REQUIRE(PngArt::Shape_From_Files("A", Read_Art, shp, reason));
	AssetDecode::Picture const picture = AssetDecode::Shp(shp, 0, Index_Palette());
	REQUIRE(picture.Pixels.size() == 4);
	for (std::size_t at = 0; at < 4; at++) {
		CHECK((picture.Pixels[at] & 0xFF) == indices[at]);
	}
}


TEST_CASE("the artist chooses to keep or discard alpha")
{
	ArtOptionsStruct options;
	std::string reason;
	CHECK(options.Keeps("any.png"));
	REQUIRE(ArtOptionsStruct::Parse("{\"alpha\":\"discard\",\"alphaFiles\":{\"glow.png\":\"keep\"}}", options, reason));
	CHECK_FALSE(options.Keeps("title.png"));
	CHECK(options.Keeps("GLOW.PNG"));
	CHECK_FALSE(ArtOptionsStruct::Parse("{\"alpha\":\"soft\"}", options, reason));

	std::filesystem::path const folder = Fresh_Folder("opents_art_options");
	Write_Pak(folder / "a.otspak", {{"otspak.json", "{\"version\":\"1\",\"alpha\":\"discard\"}"}, {"x.png", "x"}});
	REQUIRE(PakStore::Mount_Folder(folder.string()) == 1);
	CHECK(PakStore::Archives()[0].Version == "1");
	CHECK_FALSE(PakStore::Archives()[0].Art.Keeps("x.png"));
	PakStore::Unmount_All();
}


TEST_CASE("unpacked bytes are counted per archive")
{
	std::filesystem::path const folder = Fresh_Folder("opents_pak_bytes");
	Write_Pak(folder / "a.otspak", {{"x.bin", std::string(100, 'x')}, {"y.bin", std::string(50, 'y')}});
	REQUIRE(PakStore::Mount_Folder(folder.string()) == 1);

	CHECK(PakStore::Cached_Bytes(0) == 0);
	CHECK(Read("x.bin").size() == 100);
	CHECK(PakStore::Cached_Bytes(0) == 101);		// One spare byte an entry.
	CHECK(PakStore::Cached_Bytes(1) == 0);
	PakStore::Unmount_All();
}


static PakInfoStruct Info(std::string const & name, std::string const & version)
{
	PakInfoStruct info;
	info.Name = name;
	info.Version = version;
	return(info);
}


TEST_CASE("a save's pak record reports what differs")
{
	std::vector<PakInfoStruct> const saved = {Info("art.otspak", "1.0"), Info("rules.otspak", ""), Info("old.otspak", "2")};
	std::string const record = PakRecord::Describe(saved);

	CHECK(PakRecord::Compare(record, saved).empty());
	CHECK(PakRecord::Compare("", saved).empty());
	CHECK(PakRecord::Compare("junk", saved).empty());

	std::vector<PakInfoStruct> const now = {Info("ART.otspak", "1.1"), Info("rules.otspak", ""), Info("new.otspak", "1")};
	std::vector<std::string> const differences = PakRecord::Compare(record, now);
	REQUIRE(differences.size() == 3);
	CHECK(differences[0] == "ART.OTSPAK is version 1.1, the save used version 1.0");
	CHECK(differences[1] == "OLD.OTSPAK is missing, the save used version 2");
	CHECK(differences[2] == "NEW.OTSPAK was not there when the game was saved");

	// A game saved without paks still has a record.
	CHECK(PakRecord::Compare(PakRecord::Describe({}), now).size() == 3);
}


TEST_CASE("an oversized record is cut at a whole line")
{
	std::vector<PakInfoStruct> many;
	for (int index = 0; index < 3000; index++) {
		many.push_back(Info("pak" + std::to_string(index) + std::string(20, 'x'), "1"));
	}
	std::string const record = PakRecord::Describe(many);

	CHECK(record.size() <= PakRecord::LIMIT + 3);
	CHECK(PakRecord::Compare(record, many).empty());
}
