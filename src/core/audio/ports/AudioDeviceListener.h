// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <string_view>

namespace gc::audio {

/// Receives device events on the main thread.
class AudioDeviceListener {
public:
    AudioDeviceListener() = default;
    AudioDeviceListener(const AudioDeviceListener&) = delete;
    AudioDeviceListener& operator=(const AudioDeviceListener&) = delete;
    AudioDeviceListener(AudioDeviceListener&&) = delete;
    AudioDeviceListener& operator=(AudioDeviceListener&&) = delete;
    virtual ~AudioDeviceListener() = default;

    /// The user or the driver changed the device, rate, buffer or channels; `AudioDevice::setup` has the new values.
    virtual void onSetupChanged() = 0;
    /// The device stopped working (unplugged, taken by another application); the callback no longer runs.
    virtual void onDeviceLost(std::string_view reason) = 0;
};

} // namespace gc::audio
