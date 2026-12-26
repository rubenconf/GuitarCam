// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/session/Document.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>
#include <vector>

using gc::session::Document;

TEST_CASE("A document finds attributes by name", "[session]")
{
    const Document document{.type = "Track", .attributes = {{"name", "Guitar"}, {"gain", "-6"}}, .children = {}};

    CHECK(document.attribute("gain") == "-6");
    CHECK_FALSE(document.attribute("mute").has_value());
}

TEST_CASE("Setting an attribute replaces it in place or appends it", "[session]")
{
    Document document{.type = "Track", .attributes = {{"name", "Guitar"}, {"gain", "-6"}}, .children = {}};

    document.setAttribute("name", "Bass");
    document.setAttribute("mute", "true");

    using Attributes = std::vector<std::pair<std::string, std::string>>;
    CHECK(document.attributes == Attributes{{"name", "Bass"}, {"gain", "-6"}, {"mute", "true"}});
}

TEST_CASE("A document finds the first child of a type", "[session]")
{
    const Document first{.type = "Track", .attributes = {{"id", "1"}}, .children = {}};
    const Document second{.type = "Track", .attributes = {{"id", "2"}}, .children = {}};
    const Document document{.type = "Session", .attributes = {}, .children = {first, second}};

    REQUIRE(document.child("Track") != nullptr);
    CHECK(document.child("Track")->attribute("id") == "1");
    CHECK(document.child("Monitor") == nullptr);
}
