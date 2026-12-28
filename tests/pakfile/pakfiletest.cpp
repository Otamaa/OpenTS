#include "pakfile.h"
#include "asset/assetdecode.h"
#include "pakmanifest.h"

#include <doctest/doctest.h>
#include <miniz/miniz.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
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


static std::vector<std::uint8_t> Shape_Of(char const * name)
{
	void const * data = nullptr;
	int size = 0;
	if (!PakStore::Find_Shape(name, &data, &size)) {
		return(std::vector<std::uint8_t>());
	}
	auto const * bytes = static_cast<std::uint8_t const *>(data);
	return(std::vector<std::uint8_t>(bytes, bytes + size));
}


TEST_CASE("an art request is recognised by its PNG name")
{
	CHECK(PakStore::Png_Name("myicon.png") == "MYICON.PNG");
	CHECK(PakStore::Png_Name("MYICON.PNG.SHP") == "MYICON.PNG");
	CHECK(PakStore::Png_Name("dir/gapowr.png.tem") == "GAPOWR.PNG");
	CHECK(PakStore::Png_Name("E1.SHP").empty());
	CHECK(PakStore::Png_Name("A.PNGX").empty());
	CHECK(PakStore::Png_Name(nullptr).empty());
}


TEST_CASE("numbered frames build one shape, under the PNG name only")
{
	std::vector<unsigned char> const first = {0, 0, 0, 0, 0, 16, 0, 200, 0, 0, 255, 0};
	std::vector<unsigned char> const empty(12, 0);
	std::filesystem::path const folder = Fresh_Folder("opents_png_shp");
	Write_Pak(folder / "a.otspak", {{"e1_0000.png", Make_Png(4, 3, 3, first)}, {"e1_0001.png", Make_Png(4, 3, 3, empty)},
		{"e1.shp", "native"}, {"icon.png", Make_Png(4, 3, 3, first)}});
	REQUIRE(PakStore::Mount_Folder(folder.string()) == 1);

	std::vector<std::uint8_t> const shp = Shape_Of("E1.PNG.SHP");
	REQUIRE(AssetDecode::Shp_Frames(shp) == 2);
	CHECK(AssetDecode::Shp_Frames(Shape_Of("icon.png")) == 1);
	CHECK(Read("e1.shp") == "native");

	AssetDecode::Picture const picture = AssetDecode::Shp(shp, 0, Index_Palette());
	REQUIRE(picture.Pixels.size() == 12);
	for (std::size_t at = 0; at < 12; at++) {
		CHECK((picture.Pixels[at] & 0xFF) == first[at]);
	}
	PakStore::Unmount_All();
}


TEST_CASE("art that cannot be built gives nothing")
{
	std::vector<unsigned char> const rgb(12, 9);
	std::filesystem::path const folder = Fresh_Folder("opents_png_bad");
	Write_Pak(folder / "a.otspak", {{"x.png", Make_Png(2, 2, 2, rgb)}, {"y_0001.png", "gap"}, {"z.png", "broken"}});
	REQUIRE(PakStore::Mount_Folder(folder.string()) == 1);

	CHECK(Shape_Of("x.png").empty());
	CHECK(Shape_Of("y.png").empty());
	CHECK(Shape_Of("z.png").empty());
	CHECK(Shape_Of("missing.png").empty());
	PakStore::Unmount_All();
}


TEST_CASE("loose PNG art beats a pak")
{
	std::filesystem::path const folder = Fresh_Folder("opents_png_loose");
	std::filesystem::create_directories(folder / "shapes" / "infantry");
	Write_Pak(folder / "a.otspak", {{"e2.png", "broken"}});
	std::ofstream(folder / "shapes" / "infantry" / "e2_0000.png", std::ios::binary) << Make_Png(2, 2, 3, {1, 2, 3, 4});

	REQUIRE(PakStore::Mount_Folder(folder.string()) == 1);
	CHECK(PakStore::Mount_Loose({(folder / "shapes").string(), (folder / "missing").string()}) == 2);
	CHECK(AssetDecode::Shp_Frames(Shape_Of("e2.png")) == 1);
	CHECK(PakStore::Source_Of("E2.PNG") == 1);
	PakStore::Unmount_All();
}
