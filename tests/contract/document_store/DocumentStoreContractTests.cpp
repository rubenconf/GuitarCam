// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The DocumentStore contract (core/session/ports/DocumentStore.h), run against the fake and every adapter.
// To add an adapter: write a fixture with store(), corrupt(name) and hasBackup(backupName), and add it to the lists.

#include "adapters/juce/store/JuceDocumentStore.h"
#include "support/FakeDocumentStore.h"
#include "support/TemporaryDirectory.h"

#include <juce_core/juce_core.h>

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>

namespace {

using gc::session::Document;

class FakeFixture {
public:
    gc::session::DocumentStore& store() { return store_; }
    void corrupt(std::string_view name) { store_.corrupt(name); }
    [[nodiscard]] bool hasBackup(std::string_view backupName) const { return store_.hasBackup(backupName); }

private:
    gc::test::FakeDocumentStore store_;
};

class JuceFixture {
public:
    gc::session::DocumentStore& store() { return store_; }
    void corrupt(std::string_view name)
    {
        REQUIRE(
            directory().getChildFile(juce::String{std::string{name}} + ".xml").replaceWithText("<settings a=\"1\""));
    }
    [[nodiscard]] bool hasBackup(std::string_view backupName) const
    {
        return directory().getChildFile(juce::String{std::string{backupName}}).existsAsFile();
    }

private:
    [[nodiscard]] juce::File directory() const { return juce::File{juce::String{temporary_.path().string()}}; }

    gc::test::TemporaryDirectory temporary_;
    gc::adapters::JuceDocumentStore store_{directory()};
};

Document sample()
{
    Document track{.type = "Track", .attributes = {{"name", "Guitar"}, {"gain", "-6.5"}}, .children = {}};
    Document empty{.type = "Empty", .attributes = {}, .children = {}};
    return Document{.type = "GuitarCamSession",
        .attributes = {{"schemaVersion", "1"}, {"zeta", "first attribute stays first"},
            {"title", "Caf\xc3\xa9 \xe2\x80\x93 M\xc3\xbasica \xf0\x9f\x8e\xb8"},
            {"markup", "<a href=\"x\">&amp; 'quoted'</a>"}, {"lines", "one\ntwo\r\n\tthree"}, {"blank", ""}},
        .children = {track, empty, track}};
}

} // namespace

TEMPLATE_TEST_CASE("DocumentStore gives back exactly what it saved", "[contract][store]", FakeFixture, JuceFixture)
{
    TestType fixture;

    REQUIRE(fixture.store().save("session", sample()).has_value());
    const auto loaded = fixture.store().load("session");

    REQUIRE(loaded.has_value());
    CHECK(*loaded == sample());
}

TEMPLATE_TEST_CASE("DocumentStore replaces a saved document", "[contract][store]", FakeFixture, JuceFixture)
{
    TestType fixture;
    const Document newer{.type = "GuitarCamSession", .attributes = {{"schemaVersion", "2"}}, .children = {}};

    REQUIRE(fixture.store().save("session", sample()).has_value());
    REQUIRE(fixture.store().save("session", newer).has_value());

    CHECK(fixture.store().load("session") == newer);
}

TEMPLATE_TEST_CASE("DocumentStore keeps documents apart by name", "[contract][store]", FakeFixture, JuceFixture)
{
    TestType fixture;
    const Document settings{.type = "GuitarCamSettings", .attributes = {}, .children = {}};

    REQUIRE(fixture.store().save("session", sample()).has_value());
    REQUIRE(fixture.store().save("settings", settings).has_value());

    CHECK(fixture.store().load("session") == sample());
    CHECK(fixture.store().load("settings") == settings);
}

TEMPLATE_TEST_CASE(
    "DocumentStore reports a missing document as NotFound", "[contract][store]", FakeFixture, JuceFixture)
{
    TestType fixture;

    const auto loaded = fixture.store().load("settings");

    REQUIRE_FALSE(loaded.has_value());
    CHECK(loaded.error().code == gc::ErrorCode::NotFound);
}

TEMPLATE_TEST_CASE(
    "DocumentStore reports an unreadable document as DataLoss", "[contract][store]", FakeFixture, JuceFixture)
{
    TestType fixture;
    fixture.corrupt("settings");

    const auto loaded = fixture.store().load("settings");

    REQUIRE_FALSE(loaded.has_value());
    CHECK(loaded.error().code == gc::ErrorCode::DataLoss);
}

TEMPLATE_TEST_CASE(
    "DocumentStore refuses invalid names and keeps the old document", "[contract][store]", FakeFixture, JuceFixture)
{
    TestType fixture;
    REQUIRE(fixture.store().save("session", sample()).has_value());

    const Document badType{.type = "1track", .attributes = {}, .children = {}};
    const Document badAttribute{.type = "Track", .attributes = {{"has space", "x"}}, .children = {}};
    const Document badChild{.type = "Session", .attributes = {}, .children = {badType}};

    for (const auto& bad : {badType, badAttribute, badChild}) {
        const auto saved = fixture.store().save("session", bad);
        REQUIRE_FALSE(saved.has_value());
        CHECK(saved.error().code == gc::ErrorCode::InvalidArgument);
    }
    CHECK(fixture.store().load("session") == sample());
}

TEMPLATE_TEST_CASE("DocumentStore moves a document aside as a backup", "[contract][store]", FakeFixture, JuceFixture)
{
    TestType fixture;
    fixture.corrupt("settings");

    const auto backup = fixture.store().moveAside("settings");

    REQUIRE(backup.has_value());
    CHECK(fixture.hasBackup(*backup));
    CHECK(fixture.store().load("settings").error().code == gc::ErrorCode::NotFound);
}

TEMPLATE_TEST_CASE("DocumentStore cannot move aside a missing document", "[contract][store]", FakeFixture, JuceFixture)
{
    TestType fixture;

    CHECK_FALSE(fixture.store().moveAside("settings").has_value());
}
