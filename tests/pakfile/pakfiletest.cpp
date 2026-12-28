#include "pakfile.h"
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
