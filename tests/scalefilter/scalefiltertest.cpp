/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Holds the [Video] ScaleFilter and Sharpness parsing and the rule for when the filter
// pass runs. Needs no game data and no renderer.

#include "scalefilter.h"

#include "doctest/doctest.h"


TEST_CASE("every filter name reads back as its own value")
{
	for (int index = 0; index < ScaleFilter::SCALE_FILTER_COUNT; index++) {
		ScaleFilter::Type const type = static_cast<ScaleFilter::Type>(index);
		CHECK(ScaleFilter::From_Name(ScaleFilter::Name(type), ScaleFilter::SCALE_FILTER_NONE) == type);
	}
}


TEST_CASE("names ignore case and unknown names keep the fallback")
{
	CHECK(ScaleFilter::From_Name("XBRZ", ScaleFilter::SCALE_FILTER_NONE) == ScaleFilter::SCALE_FILTER_XBRZ);
	CHECK(ScaleFilter::From_Name("xBR2", ScaleFilter::SCALE_FILTER_LANCZOS2) == ScaleFilter::SCALE_FILTER_LANCZOS2);
	CHECK(ScaleFilter::From_Name("", ScaleFilter::SCALE_FILTER_XBR) == ScaleFilter::SCALE_FILTER_XBR);
}


TEST_CASE("the pass runs for an enlarged filtered frame or any sharpening")
{
	CHECK_FALSE(ScaleFilter::Is_Active(ScaleFilter::SCALE_FILTER_NONE, 0, true));
	CHECK_FALSE(ScaleFilter::Is_Active(ScaleFilter::SCALE_FILTER_XBR, 0, false));
	CHECK(ScaleFilter::Is_Active(ScaleFilter::SCALE_FILTER_XBR, 0, true));
	CHECK(ScaleFilter::Is_Active(ScaleFilter::SCALE_FILTER_NONE, 10, false));
	CHECK(ScaleFilter::Clamp_Sharpness(250) == 100);
	CHECK(ScaleFilter::Clamp_Sharpness(-5) == 0);
}
