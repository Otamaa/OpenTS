/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Holds how WorldLayerClass tells the interface from the battlefield. Needs no game data
// and no renderer.

#include "worldlayer.h"

#include "doctest/doctest.h"

#include <cstdint>
#include <vector>


static constexpr int WIDTH = 8;
static constexpr int HEIGHT = 4;
static constexpr int PITCH = WIDTH * 2;
static constexpr std::uint16_t GROUND = 0x07E0;
static constexpr std::uint16_t INK = 0xF800;

static constexpr std::uint32_t GROUND_COVERED = 0xFF00FF00u;


static LayerRectClass const FULL = {0, 0, WIDTH, HEIGHT};


TEST_CASE("a marked overlay pixel is covered and keeps the ground beneath")
{
	std::vector<std::uint16_t> surface(WIDTH * HEIGHT, GROUND);
	std::vector<std::uint32_t> layer;
	WorldLayerClass world;

	world.Reset_Marks(WIDTH, HEIGHT);
	world.Begin_Overlay(surface.data(), PITCH, WIDTH, HEIGHT);
	surface[WIDTH + 2] = INK;
	world.End_Overlay(surface.data(), PITCH);
	world.Capture(surface.data(), PITCH, WIDTH, HEIGHT, FULL, FULL, FULL);
	world.Build(surface.data(), PITCH, WIDTH, HEIGHT, layer);

	CHECK(layer[WIDTH + 2] == GROUND_COVERED);
	CHECK(layer[WIDTH + 3] == 0);
}


TEST_CASE("a pixel drawn after the capture is covered")
{
	std::vector<std::uint16_t> surface(WIDTH * HEIGHT, GROUND);
	std::vector<std::uint32_t> layer;
	WorldLayerClass world;

	world.Capture(surface.data(), PITCH, WIDTH, HEIGHT, FULL, FULL, FULL);
	surface[5] = INK;
	world.Build(surface.data(), PITCH, WIDTH, HEIGHT, layer);

	CHECK(layer[5] == GROUND_COVERED);
	CHECK(layer[4] == 0);
}


TEST_CASE("marks follow the copy to an offset destination and stay inside the battlefield")
{
	std::vector<std::uint16_t> composite(WIDTH * HEIGHT, GROUND);
	std::vector<std::uint16_t> frame(WIDTH * HEIGHT, GROUND);
	std::vector<std::uint32_t> layer;
	WorldLayerClass world;

	world.Begin_Overlay(composite.data(), PITCH, WIDTH, HEIGHT);
	composite[1] = INK;
	world.End_Overlay(composite.data(), PITCH);
	frame[3] = INK;

	// The composite's left six columns land two to the right, beside a sidebar.
	world.Capture(frame.data(), PITCH, WIDTH, HEIGHT, {2, 0, 6, HEIGHT}, {0, 0, 6, HEIGHT}, {2, 0, 6, HEIGHT});
	LayerRectClass const rect = world.Build(frame.data(), PITCH, WIDTH, HEIGHT, layer);

	CHECK(rect.X == 2);
	CHECK(rect.Width == 6);
	CHECK(layer[3] == GROUND_COVERED);
	CHECK(layer[0] == 0);
}


TEST_CASE("nothing is battlefield before a capture or after a size change")
{
	std::vector<std::uint16_t> surface(WIDTH * HEIGHT, GROUND);
	std::vector<std::uint32_t> layer;
	WorldLayerClass world;

	CHECK(world.Build(surface.data(), PITCH, WIDTH, HEIGHT, layer).Width == 0);
	world.Capture(surface.data(), PITCH, WIDTH, HEIGHT, FULL, FULL, FULL);
	CHECK(world.Build(surface.data(), PITCH, WIDTH / 2, HEIGHT, layer).Width == 0);
}
