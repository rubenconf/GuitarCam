// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/SessionMapping.h"

#include <catch2/catch_test_macros.hpp>

using gc::audio::InputSource;

TEST_CASE("Input choices are stored as text and read back", "[application][session]")
{
    for (const auto& source : {InputSource::none(), InputSource::mono(0), InputSource::mono(17),
             InputSource::stereo(0, 1), InputSource::stereo(6, 7)}) {
        CHECK(gc::application::inputFromText(gc::application::toText(source)) == source);
    }
    CHECK(gc::application::toText(InputSource::stereo(2, 3)) == "stereo 2 3");
}

TEST_CASE("Unreadable input text means no input", "[application][session]")
{
    for (const auto* text : {"", "mono", "mono -1", "mono 70000", "mono 1 2", "stereo 1", "stereo a b", "left 1"}) {
        CHECK(gc::application::inputFromText(text) == InputSource::none());
    }
}
