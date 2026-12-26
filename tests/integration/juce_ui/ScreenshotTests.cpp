// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Renders the main window in each state to PNG files for the UI review. Hidden: it needs a
// display. Run:  gc_juce_ui_tests "[screenshot]"  → build/<preset>/screenshots/*.png

#include "adapters/juce/ui/CameraModePicker.h"
#include "adapters/juce/ui/MainWindow.h"
#include "adapters/juce/ui/PluginBrowser.h"
#include "adapters/juce/ui/SettingsView.h"
#include "adapters/juce/ui/Theme.h"
#include "adapters/juce/ui/VideoView.h"
#include "core/video/FrameBuffer.h"
#include "integration/juce_ui/RecordingActions.h"
#include "support/FakeCameraCatalog.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

namespace {

void save(juce::Component& component, const juce::String& name)
{
    const auto folder = juce::File::getSpecialLocation(juce::File::currentExecutableFile)
                            .getParentDirectory()
                            .getParentDirectory()
                            .getParentDirectory()
                            .getChildFile("screenshots");
    REQUIRE(folder.createDirectory().wasOk());
    const auto file = folder.getChildFile(name + ".png");
    file.deleteFile();
    juce::FileOutputStream out{file};
    REQUIRE(out.openedOk());
    juce::PNGImageFormat png;
    REQUIRE(png.writeImageToStream(component.createComponentSnapshot(component.getLocalBounds()), out));
}

/// Colour bars, so screenshots never show a real camera.
gc::video::PreviewFrame testPattern(std::uint32_t width, std::uint32_t height)
{
    static constexpr std::array<std::array<std::uint8_t, 3>, 7> bars{{{191, 191, 191}, {0, 191, 191}, {191, 191, 0},
        {0, 191, 0}, {191, 0, 191}, {0, 0, 191}, {191, 0, 0}}}; // B, G, R
    gc::video::PreviewFrame frame{.width = width, .height = height, .pixels = {}, .number = 1};
    frame.pixels.reserve(std::size_t{width} * height * 4);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const auto& bar = bars.at(x * bars.size() / width);
            frame.pixels.insert(frame.pixels.end(), {bar[0], bar[1], bar[2], 255});
        }
    }
    return frame;
}

/// Squares of the size of a real code.
gc::video::QrCode sampleCode()
{
    gc::video::QrCode code{.size = 37, .dark = {}};
    for (std::size_t i = 0; i < code.size * code.size; ++i) {
        code.dark.push_back((i * i / 7) % 2 == 0);
    }
    return code;
}

gc::application::AudioState running()
{
    return {.status = gc::application::AudioDeviceStatus::Running,
        .setup = gc::audio::DeviceSetup{.driver = "ASIO",
            .device = "Focusrite USB ASIO",
            .sampleRate = 48'000.0,
            .bufferFrames = 128,
            .inputNames = {"Input 1", "Input 2"},
            .outputNames = {"Output 1", "Output 2"},
            .inputLatencyFrames = 154,
            .outputLatencyFrames = 166},
        .deviceName = {},
        .telemetry = {.cpuLoad = 0.08, .xruns = 0}};
}

} // namespace

TEST_CASE("Main window screenshots", "[.screenshot]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    gc::adapters::theme::LookAndFeel lookAndFeel;
    juce::Desktop::getInstance().setDefaultLookAndFeel(&lookAndFeel);
    {
        gc::test::RecordingActions actions;
        gc::video::FrameBuffer preview;
        gc::adapters::MainWindow window{"GuitarCam", actions, preview};
        auto& content = *window.getContentComponent();

        gc::application::AppState state;
        state.audio = running();
        state.track = {.input = gc::audio::InputSource::mono(0),
            .gainDb = -3.0F,
            .muted = false,
            .meterLeft = {.levelDb = -14.0F, .holdDb = -9.0F, .clipped = false},
            .meterRight = {.levelDb = -14.0F, .holdDb = -9.0F, .clipped = false},
            .plugins = {},
            .pluginLatencyFrames = 0};
        state.monitor = {.gainDb = -6.0F, .outputs = {.left = 0, .right = 1}};
        state.showDirectMonitorHint = true;
        window.show(state);
        save(content, "main-first-run");

        state.showDirectMonitorHint = false;
        state.track.meterLeft = {.levelDb = -1.0F, .holdDb = 0.0F, .clipped = true};
        state.track.meterRight = {.levelDb = -2.0F, .holdDb = -1.0F, .clipped = false};
        window.show(state);
        save(content, "main-running-clip");

        state.track.plugins = {{.name = "Amp Simulator",
                                   .vendor = "Example Audio",
                                   .bypassed = false,
                                   .missing = false,
                                   .hasEditor = true,
                                   .editorOpen = true},
            {.name = "Dragonfly Hall Reverb",
                .vendor = "Example Reverbs",
                .bypassed = true,
                .missing = false,
                .hasEditor = true,
                .editorOpen = false},
            {.name = "Old Delay",
                .vendor = "Gone",
                .bypassed = false,
                .missing = true,
                .hasEditor = false,
                .editorOpen = false}};
        state.track.pluginLatencyFrames = 64;
        const auto camera = gc::test::testCamera("cam", "USB Camera");
        state.camera = {.status = gc::application::CameraStatus::Running,
            .deviceName = camera.name,
            .mode = camera.modes.front(),
            .measuredFps = 17.2,
            .devices = {{.id = camera.id, .name = camera.name}},
            .picker = {}};
        window.show(state);
        auto pattern = testPattern(640, 360);
        preview.publish(pattern);
        auto* video = dynamic_cast<gc::adapters::VideoView*>(content.findChildWithID("video"));
        REQUIRE(video != nullptr);
        video->refreshPicture();
        save(content, "main-camera-running-slow");

        std::vector<float> levels(2'000);
        for (std::size_t i = 0; i < levels.size(); ++i) {
            const auto t = static_cast<double>(i);
            levels[i] = static_cast<float>(0.15 + (0.7 * std::abs(std::sin(t / 150.0) * std::sin(t * 1.7))));
        }
        state.backing.status = gc::application::BackingStatus::Ready;
        state.backing.name = "Slow blues in A.mp3";
        state.backing.durationSeconds = 238.0;
        state.backing.playheadSeconds = 42.0;
        state.backing.positionSeconds = 75.0;
        state.backing.waveform = std::make_shared<const std::vector<float>>(std::move(levels));
        state.backing.gainDb = -8.0F;
        state.backing.meterLeft = {.levelDb = -18.0F, .holdDb = -12.0F, .clipped = false};
        state.backing.meterRight = {.levelDb = -16.0F, .holdDb = -11.0F, .clipped = false};
        window.show(state);
        save(content, "main-backing");

        state.backing.positionSeconds.reset();
        state.recording.countdownSeconds = 10;
        state.recording.countdownLeft = 7;
        window.show(state);
        save(content, "main-countdown");
        state.recording.countdownLeft.reset();

        state.recording.transport = gc::audio::TransportState::Recording;
        state.recording.elapsedSeconds = 83.0;
        window.show(state);
        save(content, "main-recording");

        { // the picture in README.md: a take without warnings
            auto healthy = state;
            healthy.track.plugins.pop_back();
            healthy.track.plugins.front().editorOpen = false;
            healthy.track.plugins.back().bypassed = false;
            healthy.track.meterLeft = {.levelDb = -14.0F, .holdDb = -9.0F, .clipped = false};
            healthy.track.meterRight = healthy.track.meterLeft;
            healthy.camera.measuredFps = healthy.camera.mode->fps.perSecond();
            healthy.backing.positionSeconds = 125.0;
            window.show(healthy);
            save(content, "readme");
            const auto wide = window.getBounds();
            window.setSize(960, 1040); // on half of a full HD screen
            save(content, "main-half-screen");
            window.setSize(1180, 820);
            save(content, "main-narrowest-wide");
            window.setBounds(wide);
        }

        state.recording.transport = gc::audio::TransportState::Stopped;
        state.recording.videosToMake = 2;
        state.recording.finalizeProgress = 0.42;
        window.show(state);
        save(content, "main-finalizing");

        state.recording = {};
        state.recording.savedTake = std::filesystem::path{"takes"} / "2026-12-24_20-05-09";
        window.show(state);
        save(content, "main-take-saved");

        state.recording = {};
        state.recording.unfinishedTake = std::filesystem::path{"takes"} / "2026-12-24_20-05-09";
        window.show(state);
        save(content, "main-unfinished-take");

        const auto size = window.getBounds();
        window.setSize(640, 820);
        save(content, "main-minimum-size");
        window.setBounds(size);
        state.recording = {};

        gc::adapters::SettingsView settings{actions, "GuitarCam 1.2.3", {}};
        state.recording.takesFolder = std::filesystem::path{"/home/player/Videos/GuitarCam"};
        settings.show(state);
        save(settings, "settings");

        state.safeMode = true;
        window.show(state);
        save(content, "main-plugins-safe-mode");

        state.safeMode = false;
        state.pluginProblem =
            gc::Error{.code = gc::ErrorCode::Unimplemented, .message = "no usable layout", .context = {}};
        window.show(state);
        save(content, "main-plugin-problem");
        state.pluginProblem.reset();

        gc::adapters::PluginBrowser browser{actions};
        state.pluginBrowser = {.scanning = false,
            .scanDone = 0,
            .scanTotal = 0,
            .scanCurrent = {},
            .search = {},
            .results = {{.id = "1", .name = "Amp Simulator", .vendor = "Example Audio"},
                {.id = "2", .name = "Dragonfly Hall Reverb", .vendor = "Example Reverbs"},
                {.id = "3", .name = "Surge XT Effects", .vendor = "Example Effects"}},
            .knownCount = 3,
            .failedCount = 1};
        browser.show(state);
        save(browser, "plugin-browser");

        state.audio = {.status = gc::application::AudioDeviceStatus::Unavailable,
            .setup = std::nullopt,
            .deviceName = "Focusrite USB ASIO",
            .telemetry = {}};
        state.track.meterLeft = {};
        state.track.meterRight = {};
        state.camera.status = gc::application::CameraStatus::Busy;
        state.camera.measuredFps = 0.0;
        state.resetDocuments = {"settings.xml.bak-20261211T220000Z"};
        window.show(state);
        save(content, "main-unavailable-settings-reset");

        state.camera = {};
        state.resetDocuments.clear();
        window.show(state);
        save(content, "main-no-camera");

        state.camera = {.status = gc::application::CameraStatus::WaitingForPhone,
            .deviceName = "Phone (Wi-Fi)",
            .phone = gc::application::PhoneState{.address = {.url = {}, .code = sampleCode()}}};
        window.show(state);
        save(content, "main-phone-code");
        state.camera.phone->waitingLong = true;
        window.show(state);
        window.setSize(1180, 640);
        save(content, "main-phone-code-minimum-size");
        window.setBounds(size);
        state.camera = {};

        gc::adapters::CameraModePicker picker{actions};
        state.camera = {.status = gc::application::CameraStatus::Off,
            .deviceName = {},
            .mode = std::nullopt,
            .measuredFps = 0.0,
            .devices = {{.id = camera.id, .name = camera.name}, {.id = "cam2", .name = "Capture Card"}},
            .picker = {.open = true, .deviceId = camera.id, .modes = gc::video::pickerModes(camera)}};
        picker.show(state.camera);
        save(picker, "camera-mode-picker");
        state.camera.devices.push_back({.id = gc::application::phoneCameraId, .name = "Phone (Wi-Fi)"});
        state.camera.picker.deviceId = gc::application::phoneCameraId;
        state.camera.picker.modes.resize(1);
        picker.show(state.camera);
        save(picker, "camera-phone-picker");
    }
    juce::Desktop::getInstance().setDefaultLookAndFeel(nullptr);
}
