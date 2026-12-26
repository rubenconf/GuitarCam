// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// JuceDocumentStore behaviour beyond the port contract: files on disk, atomic replacement, backup names.

#include "adapters/juce/store/JuceDocumentStore.h"

#include "support/TemporaryDirectory.h"

#include <juce_core/juce_core.h>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

namespace {

using gc::session::Document;

juce::File toFile(const std::filesystem::path& path)
{
    return juce::File{juce::String{path.string()}};
}

const Document original{.type = "GuitarCamSettings", .attributes = {{"schemaVersion", "1"}}, .children = {}};

} // namespace

TEST_CASE("The XML store writes <name>.xml and creates its folder", "[juce_store]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto folder = toFile(temporary.path()).getChildFile("GuitarCam");
    gc::adapters::JuceDocumentStore store{folder};

    REQUIRE(store.save("settings", original).has_value());

    const auto file = folder.getChildFile("settings.xml");
    REQUIRE(file.existsAsFile());
    CHECK(file.loadFileAsString().contains("<GuitarCamSettings schemaVersion=\"1\""));
}

TEST_CASE("The XML store gives distinct backup names in the same second", "[juce_store]")
{
    const gc::test::TemporaryDirectory temporary;
    gc::adapters::JuceDocumentStore store{toFile(temporary.path())};

    REQUIRE(store.save("settings", original).has_value());
    const auto first = store.moveAside("settings");
    REQUIRE(store.save("settings", original).has_value());
    const auto second = store.moveAside("settings");

    REQUIRE(first.has_value());
    REQUIRE(second.has_value());
    CHECK(first->starts_with("settings.xml.bak-"));
    CHECK(first->find(':') == std::string::npos);
    CHECK(*first != *second);
}

#ifndef _WIN32
TEST_CASE("A failed save leaves the previous file whole", "[juce_store]")
{
    const gc::test::TemporaryDirectory temporary;
    gc::adapters::JuceDocumentStore store{toFile(temporary.path())};
    REQUIRE(store.save("settings", original).has_value());

    // A read-only folder: the temporary file cannot be created, so the old file must stay as it was.
    namespace fs = std::filesystem;
    fs::permissions(temporary.path(), fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write,
        fs::perm_options::remove);
    const Document newer{.type = "GuitarCamSettings", .attributes = {{"schemaVersion", "2"}}, .children = {}};
    const auto saved = store.save("settings", newer);
    fs::permissions(temporary.path(), fs::perms::owner_write, fs::perm_options::add);

    REQUIRE_FALSE(saved.has_value());
    CHECK(saved.error().code == gc::ErrorCode::Unavailable);
    CHECK(store.load("settings") == original);
}
#endif
