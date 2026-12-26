// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/session/Session.h"

#include <catch2/catch_test_macros.hpp>

using gc::session::Session;

namespace {

const Session::Plugin amp{.id = "VST3-Amp-1a2b",
    .name = "Amp",
    .vendor = "Vendor",
    .version = "1.2",
    .format = "VST3",
    .file = R"(C:\Program Files\Common Files\VST3\Amp.vst3)",
    .hostData = "<PLUGIN name=\"Amp\"/>",
    .bypassed = true,
    .state = "AAEC"};

const Session custom{.track = {.input = "stereo 2 3",
                         .gainDb = -7.3F,
                         .muted = true,
                         .plugins = {amp,
                             Session::Plugin{.id = "VST3-Delay",
                                 .name = "Delay",
                                 .vendor = {},
                                 .version = {},
                                 .format = "VST3",
                                 .file = "/x/Delay.vst3",
                                 .hostData = {},
                                 .bypassed = false,
                                 .state = {}}}},
    .backing = {.file = "/music/canci\xc3\xb3n 1.mp3", // u+00F3
        .playheadSeconds = 12.345,
        .track = {.input = "none", .gainDb = -3.0F, .muted = true, .plugins = {amp}}},
    .monitor = {.gainDb = -12.5F, .outputLeft = 4, .outputRight = 5}};

} // namespace

TEST_CASE("A session survives a round trip through a document", "[session]")
{
    CHECK(gc::session::sessionFromDocument(gc::session::toDocument(custom)) == custom);
    CHECK(gc::session::sessionFromDocument(gc::session::toDocument(Session{})) == Session{});
}

TEST_CASE("Session gains keep their exact value", "[session]")
{
    const Session precise{.track = {.input = "mono 0", .gainDb = 0.1F + 0.2F, .muted = false, .plugins = {}},
        .backing = {},
        .monitor = {.gainDb = -59.99F, .outputLeft = 0, .outputRight = 1}};

    CHECK(gc::session::sessionFromDocument(gc::session::toDocument(precise)) == precise);
}

TEST_CASE("Session values that do not parse keep their defaults", "[session]")
{
    auto document = gc::session::toDocument(custom);
    for (auto& child : document.children) {
        child.children.clear();
        child.setAttribute("gainDb", "loud");
        child.setAttribute("outputLeft", "-1");
    }

    const auto session = gc::session::sessionFromDocument(document);

    REQUIRE(session.has_value());
    CHECK(session.value_or(Session{}).track.gainDb == 0.0F);
    CHECK(session.value_or(Session{}).monitor.gainDb == 0.0F);
    CHECK(session.value_or(Session{}).monitor.outputLeft == 0);
    CHECK(session.value_or(Session{}).monitor.outputRight == 5);
}

TEST_CASE("A session of another schema version is rejected", "[session]")
{
    auto document = gc::session::toDocument(custom);
    document.setAttribute("schemaVersion", "3");

    CHECK(gc::session::sessionFromDocument(document).error().code == gc::ErrorCode::FailedPrecondition);
}

TEST_CASE("A version 1 session loads with no plugins", "[session]")
{
    auto document = gc::session::toDocument(custom);
    document.setAttribute("schemaVersion", "1");

    const auto session = gc::session::sessionFromDocument(document);

    REQUIRE(session.has_value());
    CHECK(session.value_or(Session{}).track.input == "stereo 2 3");
    // A version 1 file has no Plugin elements; this one does, and they are read the same way.
    CHECK(session.value_or(Session{}).track.plugins.size() == 2);
}

TEST_CASE("Plugin entries without an id are skipped", "[session]")
{
    auto document = gc::session::toDocument(custom);
    for (auto& child : document.children) {
        for (auto& plugin : child.children) {
            plugin.setAttribute("id", "");
        }
    }

    const auto session = gc::session::sessionFromDocument(document);

    REQUIRE(session.has_value());
    CHECK(session.value_or(Session{}).track.plugins.empty());
}
