// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/plugins/Layout.h"

#include <catch2/catch_test_macros.hpp>

using gc::plugins::Layout;

TEST_CASE("A track prefers stereo, then mono, then the mixed layouts", "[plugins]")
{
    const auto layouts = gc::plugins::preferredLayouts();

    REQUIRE(layouts.size() == 4);
    CHECK(layouts[0] == Layout{.inputs = 2, .outputs = 2});
    CHECK(layouts[1] == Layout{.inputs = 1, .outputs = 1});
    CHECK(layouts[2] == Layout{.inputs = 1, .outputs = 2});
    CHECK(layouts[3] == Layout{.inputs = 2, .outputs = 1});
}

TEST_CASE("A plugin processes as many channels as its larger side", "[plugins]")
{
    CHECK(gc::plugins::processingChannels({.inputs = 1, .outputs = 2}) == 2);
    CHECK(gc::plugins::processingChannels({.inputs = 1, .outputs = 1}) == 1);
}
