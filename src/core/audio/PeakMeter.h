// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <atomic>
#include <span>

namespace gc::audio {

/// Peak level of a stereo signal, handed from the audio thread to the main thread (realtime-audio rules:
/// one atomic per value, the main thread polls). The audio thread raises the peaks; the main thread takes
/// them, which resets them, so each reading is the peak since the previous one.
class PeakMeter {
public:
    struct Peaks {
        float left{0.0F};
        float right{0.0F};
    };

    /// Audio thread.
    void measure(std::span<const float> left, std::span<const float> right) noexcept;
    /// Main thread.
    [[nodiscard]] Peaks take() noexcept;

private:
    std::atomic<float> left_{0.0F};
    std::atomic<float> right_{0.0F};
};

} // namespace gc::audio
