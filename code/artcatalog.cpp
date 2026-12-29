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
#include <cstring>
#include <string>
#include <unordered_map>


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
// Shapes
//----------------------------------------------------------------------------
static std::unique_ptr<std::vector<std::uint8_t>> Build_Shape(std::string const & stem)
{
	auto shp = std::make_unique<std::vector<std::uint8_t>>();
	std::string reason;
	if (!PngArt::Shape_From_Files(stem, Read_Art_File, *shp, reason)) {
		DebugString("[Art] %s.PNG %s\n", stem.c_str(), reason.c_str());
		return(nullptr);
	}
	return(shp);
}


void const * ArtCatalog::Shape(char const * name)
{
	// A failure is kept as null, so it is logged once. Never destroyed.
	static auto * const shapes = new std::unordered_map<std::string, std::unique_ptr<std::vector<std::uint8_t>>>;

	std::string const stem = PngArt::Stem(name);
	if (stem.empty()) {
		return(nullptr);
	}

	auto found = shapes->find(stem);
	if (found == shapes->end()) {
		found = shapes->emplace(stem, Build_Shape(stem)).first;
	}
	return(found->second != nullptr ? found->second->data() : nullptr);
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


static std::shared_ptr<ArtPictureStruct> Load_Png(char const * name)
{
	std::vector<std::uint8_t> file;
	if (!Read_Art_File(name, file)) {
		DebugString("[Art] %s was asked for, but nothing provides it\n", name);
		return(nullptr);
	}

	PngImageStruct image;
	std::string reason;
	if (!PngArt::Decode(file, image, reason)) {
		DebugString("[Art] %s %s\n", name, reason.c_str());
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


static std::shared_ptr<ArtPictureStruct> Load_Pcx(char const * name)
{
	auto picture = std::make_shared<ArtPictureStruct>();
	CCFileClass file(name);
	Surface * const surface = Read_PCX_File(file, &picture->Palette);
	if (surface == nullptr) {
		return(nullptr);
	}

	// The PCX reader only ever makes a BSurface.
	picture->Pixels.reset(static_cast<BSurface *>(surface));
	return(picture);
}


std::shared_ptr<ArtPictureStruct const> ArtCatalog::Picture(char const * name)
{
	static std::unordered_map<std::string, std::weak_ptr<ArtPictureStruct const>> pictures;

	if (name == nullptr) {
		return(nullptr);
	}

	std::string key(name);
	std::ranges::transform(key, key.begin(), [](char letter) {return((letter >= 'a' && letter <= 'z') ? static_cast<char>(letter - 'a' + 'A') : letter);});

	if (auto shared = pictures[key].lock(); shared != nullptr) {
		return(shared);
	}

	std::shared_ptr<ArtPictureStruct const> const picture = PngArt::Stem(name).empty() ? Load_Pcx(name) : Load_Png(name);
	pictures[key] = picture;
	return(picture);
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
