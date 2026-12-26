// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/RecordingTap.h"

#include <cstddef>
#include <cstdint>
#include <deque>

namespace gc::record {

/// Places host-clock instants on the take timeline: the audio thread reports where the device clock
/// stood at the start of every block (`ClockPoint`), and an instant between two points is interpolated between them,
/// so the drift between the device clock and the host clock is followed. Outside the known points the nominal rate
/// carries the nearest point forward or back. Only the points `Memory` asks for are kept.
class ClockTrack {
public:
    /// What is remembered: how far back, and how far apart.
    struct Memory {
        std::int64_t windowNs{10'000'000'000};
        std::int64_t spacingNs{0}; ///< 0: every point
    };

    /// `startSample` is the take's first sample on the device timeline (S0).
    ClockTrack(double sampleRate, std::int64_t startSample, Memory memory);

    /// Adds the next point; points arrive in device order. Points whose host time goes backwards, or closer than
    /// the spacing, are ignored.
    void add(ClockPoint point);
    [[nodiscard]] bool empty() const noexcept { return points_.empty(); }
    [[nodiscard]] std::size_t size() const noexcept { return points_.size(); }

    /// The take sample at which `hostTimeNs` happened (negative before the take started). Needs one point.
    [[nodiscard]] std::int64_t takePosition(std::int64_t hostTimeNs) const;

private:
    [[nodiscard]] std::int64_t extrapolate(const ClockPoint& from, std::int64_t hostTimeNs) const;

    double sampleRate_;
    std::int64_t startSample_;
    Memory memory_;
    std::deque<ClockPoint> points_;
};

} // namespace gc::record
