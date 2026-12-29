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

#include "always.h"

#include "artcatalog.h"

#include "ccfile.h"
#include "dbgprint.h"
#include "dsurface.h"
#include "pakfile.h"
#include "pcx.h"
#include "pngart.h"
#include "rgb.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>


//----------------------------------------------------------------------------
// Files
//----------------------------------------------------------------------------

// Goes through the file layer, so a loose file beats a pak and a pak beats a mix.
static bool Read_Art_File(char const * name, std::vector<std::uint8_t> & bytes)
{
	CCFileClass file(name);
	if (!file.Is_Available() || !file.Open(FileClass::READ)) {
		return(false);
	}

	bytes.resize(static_cast<std::size_t>(file.Size()));
	int const length = file.Read(bytes.data(), static_cast<int>(bytes.size()));
	file.Close();
	return(length == static_cast<int>(bytes.size()));
}


// Where the file layer gets a name from, or empty if it has none.
static std::string Source_Of_File(char const * name)
{
	CCFileClass file(name);
	if (!file.Open(FileClass::READ)) {
		return(std::string());
	}
	bool const packed = file.Is_Resident();
	file.Close();

	if (!packed) {
		return("loose");
	}
	int const source = PakStore::Source_Of(name);
	return(source < 0 ? std::string("mix") : PakStore::Archives()[source].Name);
}


// Whether the artist wants this file's soft edges. A pak says so in its manifest,
// loose art in art.json. Without either, the PNG's alpha is kept.
static bool Keeps_Alpha(char const * name)
{
	CCFileClass file(name);
	if (!file.Open(FileClass::READ)) {
		return(true);
	}
	bool const packed = file.Is_Resident();
	file.Close();

	if (packed) {
		int const source = PakStore::Source_Of(name);
		return(source < 0 || PakStore::Archives()[source].Art.Keeps(name));
	}

	std::vector<std::uint8_t> text;
	if (!Read_Art_File("art.json", text)) {
		return(true);
	}

	ArtOptionsStruct options;
	std::string reason;
	if (!ArtOptionsStruct::Parse(std::string(text.begin(), text.end()), options, reason)) {
		DebugString("[Art] art.json %s\n", reason.c_str());
	}
	return(options.Keeps(name));
}


//----------------------------------------------------------------------------
// What has been built
//----------------------------------------------------------------------------
struct ShapeRecordStruct
{
	std::vector<std::uint8_t> Data;		// Empty if it failed.
	std::string Source;
	std::string Reason;
};


struct PictureRecordStruct
{
	std::weak_ptr<ArtPictureStruct const> Picture;
	std::string Source;
	std::string Reason;
};


// Keyed by the name ahead of ".PNG". Never destroyed.
static std::map<std::string, ShapeRecordStruct> & Shapes(void)
{
	static auto * const shapes = new std::map<std::string, ShapeRecordStruct>;
	return(*shapes);
}


// Keyed by the upper case file name. It holds no surfaces of its own.
static std::map<std::string, PictureRecordStruct> & Pictures(void)
{
	static auto * const pictures = new std::map<std::string, PictureRecordStruct>;
	return(*pictures);
}


//----------------------------------------------------------------------------
// Shapes
//----------------------------------------------------------------------------

// A shape's header: flags, width, height and frame count, two bytes each.
static int Shape_Field(std::vector<std::uint8_t> const & shp, int field)
{
	return(shp[field * 2] | (shp[field * 2 + 1] << 8));
}


// Frames are separate files, so they need not all come from one place.
static std::string Shape_Source(std::string const & stem, int frames)
{
	std::string source = Source_Of_File((stem + "_0000.PNG").c_str());
	if (source.empty()) {
		return(Source_Of_File((stem + ".PNG").c_str()));
	}

	for (int number = 1; number < frames; number++) {
		char suffix[16];
		std::snprintf(suffix, sizeof(suffix), "_%04d.PNG", number);
		if (Source_Of_File((stem + suffix).c_str()) != source) {
			return("several");
		}
	}
	return(source);
}


static ShapeRecordStruct Build_Shape(std::string const & stem)
{
	ShapeRecordStruct record;
	if (!PngArt::Shape_From_Files(stem, Read_Art_File, record.Data, record.Reason)) {
		DebugString("[Art] %s.PNG %s\n", stem.c_str(), record.Reason.c_str());
		record.Data.clear();
		return(record);
	}

	record.Source = Shape_Source(stem, Shape_Field(record.Data, 3));
	return(record);
}


void const * ArtCatalog::Shape(char const * name)
{
	std::string const stem = PngArt::Stem(name);
	if (stem.empty()) {
		return(nullptr);
	}

	// A failure is remembered too, so it is logged once.
	auto found = Shapes().find(stem);
	if (found == Shapes().end()) {
		found = Shapes().emplace(stem, Build_Shape(stem)).first;
	}
	return(found->second.Data.empty() ? nullptr : found->second.Data.data());
}


std::vector<std::uint8_t> ArtCatalog::Shape_Data(std::string const & name)
{
	auto const found = Shapes().find(PngArt::Stem(name.c_str()));
	return(found != Shapes().end() ? found->second.Data : std::vector<std::uint8_t>());
}


//----------------------------------------------------------------------------
// Pictures
//----------------------------------------------------------------------------
static void Fill_Indexed(BSurface & surface, PngImageStruct const & image)
{
	auto * const pixels = static_cast<std::uint8_t *>(surface.Lock());
	for (int y = 0; y < image.Height; y++) {
		std::memcpy(pixels + y * surface.Stride(), image.Pixels.data() + static_cast<std::size_t>(y) * image.Width, image.Width);
	}
	surface.Unlock();
}


static void Fill_Colour(BSurface & surface, PngImageStruct const & image)
{
	auto * const pixels = static_cast<std::uint8_t *>(surface.Lock());
	std::uint8_t const * source = image.Pixels.data();

	for (int y = 0; y < image.Height; y++) {
		auto * const row = reinterpret_cast<unsigned short *>(pixels + y * surface.Stride());
		for (int x = 0; x < image.Width; x++, source += 3) {
			row[x] = static_cast<unsigned short>(DSurface::Build_Hicolor_Pixel(source[0], source[1], source[2]));
		}
	}
	surface.Unlock();
}


static std::shared_ptr<ArtPictureStruct> Load_Png(char const * name, std::string & reason)
{
	std::vector<std::uint8_t> file;
	if (!Read_Art_File(name, file)) {
		reason = "was asked for, but nothing provides it";
		return(nullptr);
	}

	PngImageStruct image;
	if (!PngArt::Decode(file, image, reason)) {
		return(nullptr);
	}

	auto picture = std::make_shared<ArtPictureStruct>();
	picture->Pixels = std::make_unique<BSurface>(image.Width, image.Height, image.Indexed ? 1 : 2);

	if (image.Indexed) {
		std::memcpy(static_cast<void *>(&picture->Palette), image.Palette.data(), image.Palette.size());
		Fill_Indexed(*picture->Pixels, image);
		return(picture);
	}

	Fill_Colour(*picture->Pixels, image);
	picture->Alpha = std::move(image.Alpha);

	// Discarding soft edges leaves a cut out: each pixel is solid or absent.
	if (!picture->Alpha.empty() && !Keeps_Alpha(name)) {
		for (std::uint8_t & alpha : picture->Alpha) {
			alpha = (alpha < 128) ? 0 : 255;
		}
	}
	return(picture);
}


static std::shared_ptr<ArtPictureStruct> Load_Pcx(char const * name, std::string & reason)
{
	auto picture = std::make_shared<ArtPictureStruct>();
	CCFileClass file(name);
	Surface * const surface = Read_PCX_File(file, &picture->Palette);
	if (surface == nullptr) {
		reason = "could not be read as a PCX";
		return(nullptr);
	}

	// The PCX reader only ever makes a BSurface.
	picture->Pixels.reset(static_cast<BSurface *>(surface));
	return(picture);
}


static std::string Upper(std::string text)
{
	for (char & letter : text) {
		if (letter >= 'a' && letter <= 'z') {
			letter = static_cast<char>(letter - 'a' + 'A');
		}
	}
	return(text);
}


std::shared_ptr<ArtPictureStruct const> ArtCatalog::Picture(char const * name)
{
	if (name == nullptr) {
		return(nullptr);
	}

	PictureRecordStruct & record = Pictures()[Upper(name)];
	if (auto shared = record.Picture.lock(); shared != nullptr) {
		return(shared);
	}

	// Loaded afresh, since the name may now come from somewhere else.
	record.Reason.clear();
	std::shared_ptr<ArtPictureStruct const> const picture = PngArt::Stem(name).empty() ? Load_Pcx(name, record.Reason) : Load_Png(name, record.Reason);
	record.Picture = picture;
	record.Source = Source_Of_File(name);

	if (picture == nullptr) {
		DebugString("[Art] %s %s\n", name, record.Reason.c_str());
	}
	return(picture);
}


//----------------------------------------------------------------------------
// Report
//----------------------------------------------------------------------------
static ArtReportStruct Report_Shape(std::string const & stem, ShapeRecordStruct const & record)
{
	ArtReportStruct report;
	report.Name = stem + ".PNG";
	report.Source = record.Source;
	report.Reason = record.Reason;
	report.IsShape = true;
	if (record.Data.empty()) {
		return(report);
	}

	report.Width = Shape_Field(record.Data, 1);
	report.Height = Shape_Field(record.Data, 2);
	report.Frames = Shape_Field(record.Data, 3);
	report.Bytes = record.Data.size();
	return(report);
}


std::vector<ArtReportStruct> ArtCatalog::Report(void)
{
	std::vector<ArtReportStruct> reports;
	for (auto const & [stem, record] : Shapes()) {
		reports.push_back(Report_Shape(stem, record));
	}

	for (auto const & [name, record] : Pictures()) {
		long const users = record.Picture.use_count();
		auto const picture = record.Picture.lock();
		if (picture == nullptr && record.Reason.empty()) {
			continue;
		}

		ArtReportStruct report;
		report.Name = name;
		report.Source = record.Source;
		report.Reason = record.Reason;
		if (picture != nullptr) {
			report.Width = picture->Pixels->Get_Width();
			report.Height = picture->Pixels->Get_Height();
			report.Bits = picture->Pixels->Bytes_Per_Pixel() * 8;
			report.Bytes = static_cast<std::size_t>(report.Width) * report.Height * picture->Pixels->Bytes_Per_Pixel() + picture->Alpha.size();
			report.Users = users;
		}
		reports.push_back(std::move(report));
	}
	return(reports);
}


//----------------------------------------------------------------------------
// Blending
//----------------------------------------------------------------------------
static unsigned short Mix(unsigned short over, unsigned short under, int alpha)
{
	RGBClass const top = DSurface::Deconstruct_Hicolor_Pixel(over);
	RGBClass const bottom = DSurface::Deconstruct_Hicolor_Pixel(under);

	auto const channel = [alpha](int a, int b) {return((a * alpha + b * (255 - alpha)) / 255);};
	return(static_cast<unsigned short>(DSurface::Build_Hicolor_Pixel(
		channel(top.Get_Red(), bottom.Get_Red()),
		channel(top.Get_Green(), bottom.Get_Green()),
		channel(top.Get_Blue(), bottom.Get_Blue()))));
}


void ArtPictureStruct::Blit(Surface & dest, Rect const & destrect, Rect const & sourcerect) const
{
	if (Alpha.empty() || dest.Bytes_Per_Pixel() != 2) {
		dest.Blit_From(destrect, *Pixels, sourcerect);
		return;
	}
	if (destrect.Width <= 0 || destrect.Height <= 0) {
		return;
	}

	int const left = std::max(destrect.X, 0);
	int const top = std::max(destrect.Y, 0);
	int const right = std::min(destrect.X + destrect.Width, dest.Get_Width());
	int const bottom = std::min(destrect.Y + destrect.Height, dest.Get_Height());
	if (left >= right || top >= bottom) {
		return;
	}

	auto * const target = static_cast<std::uint8_t *>(dest.Lock());
	if (target == nullptr) {
		return;
	}
	auto const * const source = static_cast<std::uint8_t const *>(Pixels->Lock());

	for (int y = top; y < bottom; y++) {
		int const from_y = sourcerect.Y + (y - destrect.Y) * sourcerect.Height / destrect.Height;
		if (from_y < 0 || from_y >= Pixels->Get_Height()) {
			continue;
		}

		auto * const out = reinterpret_cast<unsigned short *>(target + y * dest.Stride());
		auto const * const in = reinterpret_cast<unsigned short const *>(source + from_y * Pixels->Stride());

		for (int x = left; x < right; x++) {
			int const from_x = sourcerect.X + (x - destrect.X) * sourcerect.Width / destrect.Width;
			if (from_x < 0 || from_x >= Pixels->Get_Width()) {
				continue;
			}

			int const alpha = Alpha[static_cast<std::size_t>(from_y) * Pixels->Get_Width() + from_x];
			if (alpha == 0) {
				continue;
			}
			out[x] = (alpha == 255) ? in[from_x] : Mix(in[from_x], out[x], alpha);
		}
	}

	Pixels->Unlock();
	dest.Unlock();
}
