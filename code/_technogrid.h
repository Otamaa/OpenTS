/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Design follows EA's Command & Conquer Generals Zero Hour source.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#pragma once

#include "spatialgrid.h"

#include <vector>

class Coord;
class TechnoClass;

// Every TechnoClass, in the order of the Technos list.
extern SpatialGridClass<TechnoClass> TechnoGrid;

// Fills found with every techno within radius leptons on both axes, and some
// beyond it, in Technos order. The caller applies its own distance test.
void Technos_Near(Coord const & center, int radius, std::vector<TechnoClass *> & found);
