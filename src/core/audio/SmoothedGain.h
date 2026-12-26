// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>
#include <span>

namespace gc::audio {

/// A gain that moves to each new target in a straight line over `rampSeconds`, so fader moves and mutes do
/// not click. Audio thread only. Own code rather than JUCE's `SmoothedValue`: the core is standard C++
/// only, and a linear ramp is a few lines.
class SmoothedGain {
public:
    static constexpr double rampSeconds = 0.020;

    explicit SmoothedGain(float initial = 1.0F) noexcept;

    /// Sets the ramp length for `sampleRate` and jumps to the current target (no ramp after a device start).
    void prepare(double sampleRate) noexcept;

    /// Multiplies `left` and `right` (same length) by the gain, ramping towards `target`.
    void apply(float target, std::span<float> left, std::span<float> right) noexcept;

    [[nodiscard]] float current() const noexcept { return current_; }

private:
    float current_;
    float target_;
    float step_{0.0F};
    std::size_t remaining_{0};
    std::size_t rampFrames_{1};
};

} // namespace gc::audio
