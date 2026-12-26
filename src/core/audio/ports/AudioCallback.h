// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace gc::audio {

/// The device's stream format, fixed between `AudioCallback::prepare` and `AudioCallback::release`.
struct DeviceFormat {
    double sampleRate{0.0};
    std::size_t maxBlockFrames{0};
    std::size_t inputChannels{0};
    std::size_t outputChannels{0};
};

/// One device block: non-interleaved channel buffers of `frames` samples each.
struct AudioIo {
    std::span<const float* const> inputs;
    std::span<float* const> outputs;
    std::size_t frames{0};
    std::int64_t hostTimeNs{0}; ///< When the device delivered the block (steady clock); filled by the adapter.
};

/// Driving port: the audio device calls the engine.
/// `prepare` and `release` run on a non-audio thread while no `process` call is running; they may allocate.
/// `process` runs on the audio thread and must be real-time safe: no allocation, locks,
/// waits, logging or I/O. `frames` never exceeds `DeviceFormat::maxBlockFrames` but may vary from call to call.
class AudioCallback {
public:
    AudioCallback() = default;
    AudioCallback(const AudioCallback&) = delete;
    AudioCallback& operator=(const AudioCallback&) = delete;
    AudioCallback(AudioCallback&&) = delete;
    AudioCallback& operator=(AudioCallback&&) = delete;
    virtual ~AudioCallback() = default;

    virtual void prepare(const DeviceFormat& format) = 0;
    virtual void process(const AudioIo& io) noexcept = 0;
    virtual void release() = 0;
};

} // namespace gc::audio
