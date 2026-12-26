// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/PeakMeter.h"

#include <algorithm>
#include <cmath>

namespace gc::audio {

namespace {

float peakOf(std::span<const float> samples) noexcept
{
    float peak = 0.0F;
    for (const float sample : samples) {
        peak = std::max(peak, std::abs(sample));
    }
    return peak;
}

/// Raises `stored` to `peak` unless it already holds more. Lock-free: the loop only repeats when the main
/// thread's `take` swapped the value in between, so it ends after a few iterations at most.
void raise(std::atomic<float>& stored, float peak) noexcept
{
    float current = stored.load(std::memory_order_relaxed);
    while (peak > current && !stored.compare_exchange_weak(current, peak, std::memory_order_relaxed)) {
    }
}

} // namespace

void PeakMeter::measure(std::span<const float> left, std::span<const float> right) noexcept
{
    raise(left_, peakOf(left));
    raise(right_, peakOf(right));
}

PeakMeter::Peaks PeakMeter::take() noexcept
{
    return {.left = left_.exchange(0.0F, std::memory_order_relaxed),
        .right = right_.exchange(0.0F, std::memory_order_relaxed)};
}

} // namespace gc::audio
