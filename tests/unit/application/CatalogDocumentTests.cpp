// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/CatalogDocument.h"

#include <catch2/catch_test_macros.hpp>

using gc::plugins::PluginCatalog;

TEST_CASE("The plugin catalogue survives a round trip through its document", "[application][catalog]")
{
    const PluginCatalog catalog{.plugins = {gc::plugins::PluginDescription{.id = "VST3-Amp-1",
                                    .name = "Amp \xc3\xa9",
                                    .vendor = "Vendor",
                                    .version = "1.2",
                                    .format = "VST3",
                                    .file = R"(C:\Program Files\Common Files\VST3\Amp.vst3)",
                                    .instrument = true,
                                    .hostData = "<PLUGIN name=\"Amp\"/>"}},
        .failedFiles = {"/plugins/crash.vst3"}};

    const auto loaded = gc::application::catalogFromDocument(gc::application::toDocument(catalog));

    REQUIRE(loaded.has_value());
    CHECK(*loaded == catalog);
}

TEST_CASE("Catalogue entries without an id or file are dropped", "[application][catalog]")
{
    auto document =
        gc::application::toDocument(PluginCatalog{.plugins = {gc::plugins::PluginDescription{}}, .failedFiles = {""}});

    const auto loaded = gc::application::catalogFromDocument(document);

    REQUIRE(loaded.has_value());
    CHECK(loaded->plugins.empty());
    CHECK(loaded->failedFiles.empty());
}

TEST_CASE("A document of another kind or version is not a catalogue", "[application][catalog]")
{
    auto document = gc::application::toDocument(PluginCatalog{});
    document.setAttribute("schemaVersion", "99");

    const auto loaded = gc::application::catalogFromDocument(document);

    REQUIRE_FALSE(loaded.has_value());
    CHECK(loaded.error().code == gc::ErrorCode::FailedPrecondition);
}
