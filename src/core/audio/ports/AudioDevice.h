// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/ports/AudioCallback.h"
#include "core/audio/ports/AudioDeviceListener.h"
#include "core/base/Error.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gc::audio {

/// The open device as the user sees it (status bar, input/output selectors, log).
struct DeviceSetup {
    std::string driver; ///< e.g. "ASIO", "Windows Audio", "ALSA", "JACK"
    std::string device;
    double sampleRate{0.0};
    std::size_t bufferFrames{0};
    std::vector<std::string> inputNames;  ///< active input channels
    std::vector<std::string> outputNames; ///< active output channels
    std::size_t inputLatencyFrames{0};
    std::size_t outputLatencyFrames{0};

    bool operator==(const DeviceSetup&) const = default;
};

struct DeviceTelemetry {
    double cpuLoad{0.0}; ///< share of the block time spent in the callback, 0..1
    int xruns{-1};       ///< under/overruns reported by the driver since the device started; -1: not reported
};

/// Driven port: the audio interface. All functions are called on the main thread.
class AudioDevice {
public:
    AudioDevice() = default;
    AudioDevice(const AudioDevice&) = delete;
    AudioDevice& operator=(const AudioDevice&) = delete;
    AudioDevice(AudioDevice&&) = delete;
    AudioDevice& operator=(AudioDevice&&) = delete;
    virtual ~AudioDevice() = default;

    /// Opens the device described by `savedState` (empty: the system default) and starts calling `callback`.
    /// Fails with Unavailable, naming the device in `Error::context`, when it is missing or in use. Succeeds with
    /// no device open (`setup` is nullopt) when none is chosen or the computer has none; a device chosen later
    /// in the settings then starts the callback.
    virtual Expected<void> open(std::string_view savedState, AudioCallback& callback) = 0;
    virtual void close() = 0;

    /// The open device, or nullopt when none is open.
    [[nodiscard]] virtual std::optional<DeviceSetup> setup() const = 0;
    /// Opaque description of the current choice, to pass back to `open` after a restart.
    [[nodiscard]] virtual std::string savedState() const = 0;
    [[nodiscard]] virtual DeviceTelemetry telemetry() const = 0;

    /// Shows the device settings dialog (driver, device, rate, buffer, channels); changes arrive as `onSetupChanged`.
    virtual void showSettings() = 0;
    /// `listener` (or nullptr to detach) must outlive the device or be detached first.
    virtual void setListener(AudioDeviceListener* listener) = 0;
};

} // namespace gc::audio
