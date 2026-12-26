// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"
#include "core/application/StoredDocument.h"
#include "core/audio/ports/AudioCallback.h"
#include "core/audio/ports/AudioDevice.h"
#include "core/audio/ports/AudioDeviceListener.h"
#include "core/base/Log.h"
#include "core/session/Settings.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace gc::application {

/// Keeps the audio device open with the user's choice: opens the saved device at start, remembers every new
/// choice, and turns failures into an `AudioState` the UI explains. Main thread only.
class AudioDeviceController final : public audio::AudioDeviceListener {
public:
    AudioDeviceController(audio::AudioDevice& device, audio::AudioCallback& engine,
        StoredDocument<session::Settings>& settings, Log& log, std::function<void()> onStateChanged);
    AudioDeviceController(const AudioDeviceController&) = delete;
    AudioDeviceController& operator=(const AudioDeviceController&) = delete;
    AudioDeviceController(AudioDeviceController&&) = delete;
    AudioDeviceController& operator=(AudioDeviceController&&) = delete;
    /// Closes the device: the engine is no longer called afterwards.
    ~AudioDeviceController() override;

    /// Opens the saved device (the system default on first start).
    void start();
    /// Tries the saved device again after it was unavailable or lost.
    void retry();
    void openSettings();

    [[nodiscard]] const AudioState& state() const noexcept { return state_; }
    /// Reads the device's CPU load and xruns into the state (called by the 30 Hz refresh).
    void refreshTelemetry();

    void onSetupChanged() override;
    void onDeviceLost(std::string_view reason) override;

private:
    void open();
    void setState(AudioDeviceStatus status, std::optional<audio::DeviceSetup> setup, std::string deviceName);
    void logIfNew(const audio::DeviceSetup& setup);

    audio::AudioDevice& device_;
    audio::AudioCallback& engine_;
    StoredDocument<session::Settings>& settings_;
    Log& log_;
    std::function<void()> onStateChanged_;
    AudioState state_;
    std::optional<audio::DeviceSetup> lastLogged_;
};

} // namespace gc::application
