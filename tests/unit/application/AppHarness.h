// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// A running AppController with fakes for every port, shared by the application tests.

#include "core/application/AppController.h"
#include "core/audio/AudioEngine.h"
#include "core/base/Log.h"
#include "core/session/Settings.h"
#include "core/video/FrameBuffer.h"
#include "support/FakeAudioDevice.h"
#include "support/FakeAudioFileWriter.h"
#include "support/FakeBackingLoader.h"
#include "support/FakeCameraCatalog.h"
#include "support/FakeCameraStream.h"
#include "support/FakeDocumentStore.h"
#include "support/FakeLogSink.h"
#include "support/FakeMediaFinalizer.h"
#include "support/FakePhoneServer.h"
#include "support/FakePluginHost.h"
#include "support/FakePowerGuard.h"
#include "support/FakePreviewDecoder.h"
#include "support/FakeTakeMetadataStore.h"
#include "support/FakeTimer.h"
#include "support/FakeVideoSink.h"
#include "support/TemporaryDirectory.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace gc::test {

class AlwaysFirstInstance final : public gc::application::InstanceLock {
public:
    bool tryAcquire() override { return true; }
};

class NoLifecycle final : public gc::application::AppLifecycle {
public:
    void quit() override {}
};

class RecordingObserver final : public gc::application::AppStateObserver {
public:
    void show(const gc::application::AppState& state) override { states.push_back(state); }
    std::vector<gc::application::AppState> states;
};

inline constexpr gc::audio::DeviceFormat appFormat{
    .sampleRate = 48'000.0, .maxBlockFrames = 128, .inputChannels = 2, .outputChannels = 2};

/// A running application with fakes for every port.
struct App {
    AlwaysFirstInstance lock;
    NoLifecycle lifecycle;
    FakeLogSink sink;
    gc::Log log{sink};
    FakeDocumentStore store;
    FakeAudioDevice device{appFormat};
    gc::audio::AudioEngine engine;
    FakeBackingLoader backingLoader;
    FakeTimer timer;
    FakePluginHost pluginHost;
    FakeCameraCatalog cameras;
    FakeCameraStream cameraStream;
    FakePhoneServer phoneServer;
    FakePreviewDecoder previewDecoder;
    gc::video::FrameBuffer preview;
    FakeAudioFileWriters audioFiles;
    FakeVideoSink videoSink;
    FakeMediaFinalizer finalizer;
    FakeTakeMetadataStore takes;
    FakePowerGuard power;
    TemporaryDirectory takesFolder;
    std::optional<std::uintmax_t> freeSpace{1'000'000'000'000};
    RecordingObserver observer;
    gc::application::AppController controller{lock, lifecycle};

    void run()
    {
        REQUIRE(controller.start() == gc::application::StartOutcome::Started);
        runAgain();
    }

    /// Runs the app again after `controller.stop()`, with what it stored.
    void runAgain()
    {
        controller.run(gc::application::AppServices{.log = log,
            .store = store,
            .audioDevice = device,
            .engine = engine,
            .backingLoader = backingLoader,
            .pluginHost = pluginHost,
            .cameraCatalog = cameras,
            .cameraStream = cameraStream,
            .phoneServer = phoneServer,
            .previewDecoder = previewDecoder,
            .preview = preview,
            .recording = {.audioFiles = audioFiles,
                .videoSink = videoSink,
                .finalizer = finalizer,
                .metadata = takes,
                .power = power,
                .defaultTakesFolder = takesFolder.path(),
                .appVersion = "1.2.3",
                .localTime =
                    [] {
                        return std::chrono::local_days{std::chrono::year{2026} / 12 / 24} + std::chrono::hours{20} +
                            std::chrono::minutes{5} + std::chrono::seconds{9};
                    },
                .freeSpace = [this](const auto&) { return freeSpace; }},
            .timer = timer,
            .observer = observer});
    }

    /// Refreshes the app (30 Hz tick) until `condition` holds, for work that runs on other threads.
    bool eventually(const std::function<bool()>& condition)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
        while (std::chrono::steady_clock::now() < deadline) {
            timer.fire();
            if (condition()) {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        return condition();
    }

    /// Quits and starts again.
    void restart()
    {
        controller.stop();
        runAgain();
    }

    /// Ends the run as a crash would: the running marker says the app is still running.
    void crash()
    {
        controller.stop();
        session::Document marker{.type = "GuitarCamRunning", .attributes = {}, .children = {}};
        marker.setAttribute("cleanExit", "false");
        REQUIRE(store.save(gc::application::AppController::runningMarker, marker).has_value());
    }

    [[nodiscard]] gc::application::AudioState audio() const { return controller.state().audio; }
    [[nodiscard]] gc::application::CameraState camera() const { return controller.state().camera; }

    [[nodiscard]] session::Settings storedSettings()
    {
        const auto document = store.load(session::Settings::documentName);
        REQUIRE(document.has_value());
        const auto settings = session::settingsFromDocument(*document);
        REQUIRE(settings.has_value());
        return settings.value_or(session::Settings{});
    }

    [[nodiscard]] std::string storedDeviceState()
    {
        const auto document = store.load(gc::session::Settings::documentName);
        REQUIRE(document.has_value());
        const auto settings = gc::session::settingsFromDocument(*document);
        REQUIRE(settings.has_value());
        return settings.value_or(gc::session::Settings{}).audioDeviceState;
    }

    [[nodiscard]] std::ptrdiff_t logLinesContaining(std::string_view text) const
    {
        const auto lines = sink.lines();
        return std::ranges::count_if(lines, [text](const std::string& line) { return line.contains(text); });
    }
};

} // namespace gc::test
