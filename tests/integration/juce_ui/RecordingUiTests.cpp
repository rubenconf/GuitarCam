// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The recording panel, the sync corrections and the texts about takes.

#include "adapters/juce/ui/MainWindow.h"
#include "adapters/juce/ui/PluginChainView.h"
#include "adapters/juce/ui/RecordingPanel.h"
#include "adapters/juce/ui/RecordingText.h"
#include "adapters/juce/ui/SettingsView.h"
#include "adapters/juce/ui/TrackStrip.h"
#include "core/video/FrameBuffer.h"
#include "integration/juce_ui/RecordingActions.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <filesystem>

using gc::application::AppState;
using gc::application::RecordingProblem;
using gc::audio::TransportState;
using gc::test::RecordingActions;

namespace {

AppState withTransport(TransportState transport)
{
    AppState state;
    state.audio.status = gc::application::AudioDeviceStatus::Running;
    state.recording.transport = transport;
    state.track.input = gc::audio::InputSource::mono(0);
    return state;
}

juce::Button& button(juce::Component& view, const juce::String& id)
{
    auto* found = dynamic_cast<juce::Button*>(view.findChildWithID(id));
    REQUIRE(found != nullptr);
    return *found;
}

juce::String labelText(juce::Component& view, const juce::String& id)
{
    auto* found = dynamic_cast<juce::Label*>(view.findChildWithID(id));
    REQUIRE(found != nullptr);
    return found->getText();
}

} // namespace

TEST_CASE("The take's time reads like a clock", "[juce_ui][recording]")
{
    CHECK(gc::adapters::describeElapsed(0.0) == "0:00");
    CHECK(gc::adapters::describeElapsed(7.9) == "0:07");
    CHECK(gc::adapters::describeElapsed(754.0) == "12:34");
    CHECK(gc::adapters::describeElapsed(3'723.0) == "1:02:03");
}

TEST_CASE("The health line shows only what was lost", "[juce_ui][recording]")
{
    gc::application::RecordingState recording;
    CHECK(gc::adapters::describeHealth(recording).text.isEmpty());
    CHECK_FALSE(gc::adapters::describeHealth(recording).problem);
    recording.droppedVideoFrames = 3;
    CHECK(gc::adapters::describeHealth(recording).problem);
    CHECK(gc::adapters::describeHealth(recording).text.startsWith("3 video frames lost"));
}

TEST_CASE("Every problem with a take has a heading and an explanation", "[juce_ui][recording]")
{
    using Kind = RecordingProblem::Kind;
    const auto kind = GENERATE(
        Kind::NotStarted, Kind::AudioStopped, Kind::EndedEarly, Kind::Empty, Kind::VideoCutShort, Kind::NotFinalized);
    const auto code = GENERATE(gc::ErrorCode::ResourceExhausted, gc::ErrorCode::NotFound, gc::ErrorCode::Internal);
    const auto text =
        gc::adapters::describeRecordingProblem({.kind = kind, .error = {.code = code, .message = "x", .context = {}}});
    CHECK(text.heading.isNotEmpty());
    CHECK(text.message.isNotEmpty());
}

TEST_CASE("The recording panel offers what each state allows", "[juce_ui][recording]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    int settingsOpened = 0;
    gc::adapters::RecordingPanel panel{actions, [&] { ++settingsOpened; }};
    panel.setBounds(0, 0, 240, 236);

    SECTION("stopped")
    {
        panel.show(withTransport(TransportState::Stopped));
        CHECK(button(panel, "record").getButtonText().contains("Record"));
        CHECK(button(panel, "record").isEnabled());
        CHECK_FALSE(button(panel, "cancelFinalize").isVisible());
        CHECK_FALSE(button(panel, "openTake").isEnabled()); // nothing saved yet
        button(panel, "record").onClick();
        CHECK(actions.intents.back() == "toggleRecording");
        button(panel, "settings").onClick();
        CHECK(settingsOpened == 1);
    }
    SECTION("no audio device")
    {
        auto state = withTransport(TransportState::Stopped);
        state.audio.status = gc::application::AudioDeviceStatus::Unavailable;
        panel.show(state);
        CHECK_FALSE(button(panel, "record").isEnabled());
    }
    SECTION("recording")
    {
        auto state = withTransport(TransportState::Recording);
        state.recording.elapsedSeconds = 65.0;
        panel.show(state);
        CHECK(button(panel, "record").getButtonText().contains("Stop"));
        CHECK(button(panel, "record").isEnabled());
        CHECK(labelText(panel, "time") == "1:05");
        CHECK(labelText(panel, "status").contains("REC")); // not colour alone
    }
    SECTION("no input chosen")
    {
        auto state = withTransport(GENERATE(TransportState::Stopped, TransportState::Recording));
        state.track.input = gc::audio::InputSource::none();
        panel.show(state);
        CHECK(labelText(panel, "status") == "No input chosen: the take will be silent");
        CHECK(button(panel, "record").isEnabled()); // a take with only video is fine

        state.recording.transport = TransportState::Stopped;
        state.recording.videosToMake = 1;
        panel.show(state);
        CHECK(labelText(panel, "status") == "Making the video...");
    }
    SECTION("the take's files are being completed")
    {
        panel.show(withTransport(TransportState::Stopping));
        CHECK_FALSE(button(panel, "record").isEnabled());
        CHECK(labelText(panel, "status") == "Saving the take...");
    }
    SECTION("making the videos in the background")
    {
        auto state = withTransport(TransportState::Stopped);
        state.recording.videosToMake = 2;
        panel.show(state);
        CHECK(button(panel, "record").isEnabled()); // the next take need not wait
        CHECK(labelText(panel, "status") == "Making 2 videos...");
        REQUIRE(button(panel, "cancelFinalize").isVisible());
        button(panel, "cancelFinalize").onClick();
        CHECK(actions.intents.back() == "cancelFinalize");

        state.recording.transport = TransportState::Recording; // the take matters, not the videos
        panel.show(state);
        CHECK(labelText(panel, "status").contains("REC"));
        CHECK_FALSE(button(panel, "cancelFinalize").isVisible());
    }
    SECTION("receiving the rest of a phone's video")
    {
        auto state = withTransport(TransportState::Stopping);
        state.recording.receivingSeconds = 4.2;
        panel.show(state);
        CHECK_FALSE(button(panel, "record").isEnabled());
        CHECK(labelText(panel, "status") == "Receiving the phone's video... 5 s left");
        CHECK(button(panel, "cancelFinalize").getButtonText() == "Finish now");
        state = withTransport(TransportState::Stopped);
        state.recording.videosToMake = 1;
        panel.show(state);
        CHECK(button(panel, "cancelFinalize").getButtonText() == "Cancel");
    }
    SECTION("saved")
    {
        auto state = withTransport(TransportState::Stopped);
        state.recording.savedTake = std::filesystem::path{"takes"} / "2026-12-24_20-05-09";
        panel.show(state);
        CHECK(labelText(panel, "status") == "Take saved: 2026-12-24_20-05-09");
        CHECK(button(panel, "openTake").isEnabled());
    }
}

TEST_CASE("Holding R toggles recording once; pressing it again toggles it again", "[juce_ui][recording]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::video::FrameBuffer preview;
    gc::adapters::MainWindow window{"GuitarCam", actions, preview};
    auto& content = *window.getContentComponent();
    const juce::KeyPress r{'r', juce::ModifierKeys{}, 'r'};
    const auto toggles = [&] { return std::ranges::count(actions.intents, "toggleRecording"); };

    CHECK(content.keyPressed(r));
    CHECK(content.keyPressed(r)); // the keyboard's repeat
    CHECK(toggles() == 1);
    content.keyStateChanged(false);
    CHECK(content.keyPressed(r));
    CHECK(toggles() == 2);
}

TEST_CASE("Only the main window is on the desktop until another one is opened", "[juce_ui]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::video::FrameBuffer preview;
    const auto& desktop = juce::Desktop::getInstance();
    const int before = desktop.getNumComponents();
    gc::adapters::MainWindow window{"GuitarCam", actions, preview};
    CHECK(desktop.getNumComponents() == before + 1);

    auto* recording = window.getContentComponent()->findChildWithID("transport");
    REQUIRE(recording != nullptr);
    button(*recording, "settings").onClick();
    REQUIRE(desktop.getNumComponents() == before + 2);
    auto* settings = dynamic_cast<juce::DocumentWindow*>(desktop.getComponent(desktop.getNumComponents() - 1));
    REQUIRE(settings != nullptr);
    CHECK(settings->getName() == "Settings");
    CHECK(settings->isVisible());
    settings->closeButtonPressed();
    CHECK_FALSE(settings->isVisible());
    CHECK(window.getContentComponent()->keyPressed(juce::KeyPress{',', juce::ModifierKeys::commandModifier, 0}));
    CHECK(settings->isVisible());
}

TEST_CASE("The chain cannot change its structure while recording; Bypass can", "[juce_ui][recording]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::PluginChainView view{actions};
    const gc::application::PluginSlotView slot{
        .name = "Amp", .vendor = "V", .bypassed = false, .missing = false, .hasEditor = true, .editorOpen = false};
    auto state = withTransport(TransportState::Recording);
    state.track.plugins = {slot, slot};
    view.show(state);
    auto& row = *view.findChildWithID("slot-0");
    CHECK_FALSE(button(row, "more").isEnabled()); // move and remove
    CHECK(button(row, "bypass").isEnabled());
    CHECK(button(row, "edit").isEnabled());

    state.recording.transport = TransportState::Stopped;
    view.show(state);
    CHECK(button(*view.findChildWithID("slot-0"), "more").isEnabled());
}

TEST_CASE("Audio settings open from the monitor panel, but not while recording", "[juce_ui][recording]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::MonitorStrip monitor{actions};
    monitor.show(withTransport(TransportState::Stopped));
    REQUIRE(button(monitor, "audioSettings").isEnabled());
    button(monitor, "audioSettings").onClick();
    CHECK(actions.intents.back() == "openAudioSettings");
    monitor.show(withTransport(TransportState::Recording));
    CHECK_FALSE(button(monitor, "audioSettings").isEnabled());
}

TEST_CASE("Sync corrections show the stored values and send new ones", "[juce_ui][recording]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::SettingsView view{actions, "GuitarCam 1.2.3", {}};
    auto* camera = dynamic_cast<juce::Slider*>(view.findChildWithID("cameraOffset"));
    auto* instrument = dynamic_cast<juce::Slider*>(view.findChildWithID("instrumentOffset"));
    REQUIRE(camera != nullptr);
    REQUIRE(instrument != nullptr);

    auto state = withTransport(TransportState::Stopped);
    state.recording.instrumentOffsetMs = -12.0;
    view.show(state);
    CHECK(instrument->getValue() == -12.0);
    CHECK_FALSE(camera->isEnabled()); // no camera chosen
    CHECK(actions.intents.empty());   // showing a value is not changing it

    state.camera.status = gc::application::CameraStatus::Running;
    view.show(state);
    CHECK(camera->isEnabled());
    camera->setValue(80.0, juce::sendNotificationSync);
    CHECK(actions.intents.back() == "setCameraOffsetMs");
}

TEST_CASE("Settings show the takes folder and can go back to the default", "[juce_ui][recording]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::SettingsView view{actions, "GuitarCam 1.2.3", {}};
    auto state = withTransport(TransportState::Stopped);
    state.recording.takesFolder = std::filesystem::path{u8"takes \u00f1"};
    view.show(state);
    CHECK(labelText(view, "takesFolder") == juce::String::fromUTF8("takes \xc3\xb1"));
    button(view, "defaultFolder").onClick();
    CHECK(actions.intents.back() == "setTakesFolder ");
}

TEST_CASE("Settings say the version, the author, the licence and the trademarks", "[juce_ui]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::SettingsView view{actions, "GuitarCam 1.2.3", {}};
    const auto about = labelText(view, "about");
    CHECK(about.startsWith("GuitarCam 1.2.3, created by Ruben."));
    CHECK(about.contains("AGPLv3"));
    CHECK(about.contains("VST"));
    CHECK(about.contains("ASIO"));
}

TEST_CASE("The window says it is loading until there is something to show", "[juce_ui]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::video::FrameBuffer preview;
    gc::adapters::MainWindow window{"GuitarCam", actions, preview};
    auto& content = *window.getContentComponent();
    const auto* loading = content.findChildWithID("loading");
    REQUIRE(loading != nullptr);
    CHECK(loading->isVisible());
    CHECK(loading->getBounds() == content.getLocalBounds());

    gc::application::AppState state;
    state.track.plugins = {{.name = "Amp", .vendor = "Maker", .loading = true}};
    window.show(state);
    CHECK_FALSE(loading->isVisible());
}
