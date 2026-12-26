// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/session/Settings.h"

#include "core/session/LoadPolicy.h"
#include "support/FakeDocumentStore.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <utility>
#include <vector>

using gc::session::Document;
using gc::session::Settings;

namespace {

gc::session::Loaded<Settings> loadSettings(gc::session::DocumentStore& store)
{
    return gc::session::loadOrDefaults<Settings>(store, Settings::documentName, gc::session::settingsFromDocument);
}

const Settings custom{.audioDeviceState = "<DEVICESETUP deviceType=\"ASIO\"/>",
    .directMonitorHintDismissed = true,
    .camera = gc::session::CameraSetting{.id = R"(@device_pnp_\\?\usb#vid_0000&pid_0000#0#{guid}\global)",
        .name = "USB Camera",
        .width = 1280,
        .height = 720,
        .fpsNumerator = 30000,
        .fpsDenominator = 1001,
        .format = "mjpeg"},
    .recording = {.takesFolder = "D:/Takes \xc3\xb1", // u+00F1
        .countdownSeconds = 10,
        .instrumentOffsetMs = -1.25,
        .cameraOffsetsMs = {{"cam-a", 80.0}, {"cam-b", -12.5}}}};

} // namespace

TEST_CASE("Settings survive a round trip through a document", "[session][settings]")
{
    CHECK(gc::session::settingsFromDocument(gc::session::toDocument(custom)) == custom);
    CHECK(gc::session::settingsFromDocument(gc::session::toDocument(Settings{})) == Settings{});
}

TEST_CASE("Version 1 settings are read, without a camera", "[session][settings]")
{
    Document version1 = gc::session::toDocument(custom);
    version1.setAttribute("schemaVersion", "1");
    std::erase_if(version1.children, [](const Document& child) { return child.type == "Camera"; });
    const auto loaded = gc::session::settingsFromDocument(version1);
    REQUIRE(loaded.has_value());
    CHECK(loaded->audioDeviceState == custom.audioDeviceState);
    CHECK_FALSE(loaded->camera.has_value());
}

TEST_CASE("Version 2 settings are read, with the default recording settings", "[session][settings]")
{
    Document version2 = gc::session::toDocument(custom);
    version2.setAttribute("schemaVersion", "2");
    std::erase_if(version2.children, [](const Document& child) { return child.type == "Recording"; });
    const auto loaded = gc::session::settingsFromDocument(version2);
    REQUIRE(loaded.has_value());
    CHECK(loaded->camera == custom.camera);
    CHECK(loaded->recording == gc::session::RecordingSetting{});
}

TEST_CASE("Damaged recording values are dropped one by one", "[session][settings]")
{
    Document damaged = gc::session::toDocument(custom);
    for (auto& child : damaged.children) {
        if (child.type == "Recording") {
            child.setAttribute("instrumentOffsetMs", "nan");
            child.children.front().setAttribute("ms", "");
        }
    }
    const auto loaded = gc::session::settingsFromDocument(damaged);
    REQUIRE(loaded.has_value());
    CHECK(loaded->recording.takesFolder == custom.recording.takesFolder);
    CHECK(loaded->recording.instrumentOffsetMs == 0.0);
    CHECK(loaded->recording.cameraOffsetsMs == std::vector<std::pair<std::string, double>>{{"cam-b", -12.5}});
}

TEST_CASE("Camera offsets are kept per camera", "[session][settings]")
{
    gc::session::RecordingSetting recording;
    CHECK(recording.cameraOffsetMs("cam-a") == 0.0);
    recording.setCameraOffsetMs("cam-a", 80.0);
    recording.setCameraOffsetMs("cam-b", 5.0);
    recording.setCameraOffsetMs("cam-a", 70.0);
    CHECK(recording.cameraOffsetMs("cam-a") == 70.0);
    CHECK(recording.cameraOffsetMs("cam-b") == 5.0);
    CHECK(recording.cameraOffsetsMs.size() == 2);
}

TEST_CASE("A damaged camera entry is dropped and the rest of the settings kept", "[session][settings]")
{
    Document damaged = gc::session::toDocument(custom);
    for (auto& child : damaged.children) {
        if (child.type == "Camera") {
            child.setAttribute("width", "wide");
        }
    }
    const auto loaded = gc::session::settingsFromDocument(damaged);
    REQUIRE(loaded.has_value());
    CHECK_FALSE(loaded->camera.has_value());
    CHECK(loaded->directMonitorHintDismissed);
}

TEST_CASE("Settings documents carry the schema version", "[session][settings]")
{
    CHECK(gc::session::toDocument(custom).attribute("schemaVersion") == "3");
}

TEST_CASE("Settings reject another document type or schema version", "[session][settings]")
{
    Document otherVersion = gc::session::toDocument(custom);
    otherVersion.setAttribute("schemaVersion", "4");
    Document noVersion = gc::session::toDocument(custom);
    std::erase_if(noVersion.attributes, [](const auto& a) { return a.first == "schemaVersion"; });
    Document otherType = gc::session::toDocument(custom);
    otherType.type = "GuitarCamSession";

    CHECK(gc::session::settingsFromDocument(otherVersion).error().code == gc::ErrorCode::FailedPrecondition);
    CHECK(gc::session::settingsFromDocument(noVersion).error().code == gc::ErrorCode::FailedPrecondition);
    CHECK(gc::session::settingsFromDocument(otherType).error().code == gc::ErrorCode::InvalidArgument);
}

TEST_CASE("Missing settings give the defaults without a problem", "[session][settings]")
{
    gc::test::FakeDocumentStore store;

    const auto loaded = loadSettings(store);

    CHECK(loaded.value == Settings{});
    CHECK_FALSE(loaded.problem.has_value());
}

TEST_CASE("Stored settings are loaded", "[session][settings]")
{
    gc::test::FakeDocumentStore store;
    REQUIRE(store.save(Settings::documentName, gc::session::toDocument(custom)).has_value());

    const auto loaded = loadSettings(store);

    CHECK(loaded.value == custom);
    CHECK_FALSE(loaded.problem.has_value());
}

TEST_CASE("Unreadable settings are moved aside and replaced by defaults", "[session][settings]")
{
    gc::test::FakeDocumentStore store;
    store.corrupt(Settings::documentName);

    const auto loaded = loadSettings(store);

    CHECK(loaded.value == Settings{});
    REQUIRE(loaded.problem.has_value());
    CHECK(loaded.problem.value_or(gc::Error{}).code == gc::ErrorCode::DataLoss);
    CHECK(store.hasBackup(loaded.backupName));
    CHECK(store.load(Settings::documentName).error().code == gc::ErrorCode::NotFound);
}

TEST_CASE("Settings of another schema version are moved aside and replaced by defaults", "[session][settings]")
{
    gc::test::FakeDocumentStore store;
    Document future = gc::session::toDocument(custom);
    future.setAttribute("schemaVersion", "99");
    REQUIRE(store.save(Settings::documentName, future).has_value());

    const auto loaded = loadSettings(store);

    CHECK(loaded.value == Settings{});
    REQUIRE(loaded.problem.has_value());
    CHECK(loaded.problem.value_or(gc::Error{}).code == gc::ErrorCode::FailedPrecondition);
    CHECK(store.hasBackup(loaded.backupName));
}
