// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/session/Settings.h"
#include "unit/application/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

using gc::application::AudioDeviceStatus;
using gc::test::App;

namespace {

gc::Error unavailable(std::string device)
{
    return gc::Error{.code = gc::ErrorCode::Unavailable, .message = "in use", .context = std::move(device)};
}

} // namespace

TEST_CASE("On first start the default device is opened and shown", "[application][audio]")
{
    App app;
    app.run();

    CHECK(app.device.opens() == 1);
    CHECK(app.device.savedState().empty());
    CHECK(app.device.prepares() == 1);
    CHECK(app.audio().status == AudioDeviceStatus::Running);
    REQUIRE_FALSE(app.observer.states.empty());
    CHECK(app.observer.states.back().audio.status == AudioDeviceStatus::Running);
}

TEST_CASE("The device setup is logged when the device opens", "[application][audio]")
{
    App app;
    app.run();

    CHECK(app.logLinesContaining("Audio device: Fake 'Fake device', 48000 Hz, 128 samples") == 1);
}

TEST_CASE("The saved device is opened at start", "[application][audio]")
{
    App app;
    gc::session::Settings saved;
    saved.audioDeviceState = "<DEVICESETUP saved=\"1\"/>";
    REQUIRE(app.store.save(gc::session::Settings::documentName, gc::session::toDocument(saved)).has_value());

    app.run();

    CHECK(app.device.savedState() == saved.audioDeviceState);
}

TEST_CASE("A device that cannot be opened at start is explained and can be retried", "[application][audio]")
{
    App app;
    app.device.failNextOpen(unavailable("Focusrite USB"));

    app.run();

    CHECK(app.audio().status == AudioDeviceStatus::Unavailable);
    CHECK(app.audio().deviceName == "Focusrite USB");
    CHECK(app.device.prepares() == 0);
    CHECK(app.logLinesContaining("Audio device 'Focusrite USB' not opened (Unavailable: in use)") == 1);

    app.controller.retryAudioDevice();

    CHECK(app.audio().status == AudioDeviceStatus::Running);
    CHECK(app.device.prepares() == 1);
}

TEST_CASE("A new device choice is saved and logged once", "[application][audio]")
{
    App app;
    app.run();

    app.device.chooseDevice("Focusrite USB", "<DEVICESETUP chosen=\"1\"/>");
    app.device.chooseDevice("Focusrite USB", "<DEVICESETUP chosen=\"1\"/>");

    CHECK(app.storedDeviceState() == "<DEVICESETUP chosen=\"1\"/>");
    CHECK(app.audio().setup.value_or(gc::audio::DeviceSetup{}).device == "Focusrite USB");
    CHECK(app.logLinesContaining("'Focusrite USB'") == 1);
}

TEST_CASE("A lost device stops the engine, is explained and can be retried", "[application][audio]")
{
    App app;
    app.run();
    app.device.chooseDevice("Focusrite USB", "<DEVICESETUP chosen=\"1\"/>");

    app.device.loseDevice("the device disappeared");

    CHECK(app.device.releases() == 1);
    CHECK(app.audio().status == AudioDeviceStatus::Lost);
    CHECK(app.audio().deviceName == "Focusrite USB");
    CHECK(app.logLinesContaining("Audio device 'Focusrite USB' lost: the device disappeared") == 1);
    CHECK(app.storedDeviceState() == "<DEVICESETUP chosen=\"1\"/>");

    app.controller.retryAudioDevice();

    CHECK(app.audio().status == AudioDeviceStatus::Running);
    CHECK(app.device.savedState() == "<DEVICESETUP chosen=\"1\"/>");
}

TEST_CASE("Retry does nothing while the device is running", "[application][audio]")
{
    App app;
    app.run();

    app.controller.retryAudioDevice();

    CHECK(app.device.opens() == 1);
}

TEST_CASE("The audio settings intent shows the device settings", "[application][audio]")
{
    App app;
    app.run();

    app.controller.openAudioSettings();

    CHECK(app.device.settingsShown() == 1);
}

TEST_CASE("Stopping closes the device and detaches from it", "[application][audio]")
{
    App app;
    app.run();

    app.controller.stop();

    CHECK(app.device.releases() == 1);
    CHECK_FALSE(app.device.isOpen());
    CHECK(app.device.listener() == nullptr);
}

TEST_CASE("Unreadable settings are reported in the state", "[application][settings]")
{
    App app;
    app.store.corrupt(gc::session::Settings::documentName);

    app.run();

    REQUIRE(app.controller.state().resetDocuments.size() == 1);
    CHECK_FALSE(app.controller.state().resetDocuments.front().empty());
    CHECK(app.logLinesContaining("Stored settings reset to defaults (DataLoss") == 1);
}
