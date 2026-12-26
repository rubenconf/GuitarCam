// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/ClockTrack.h"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace gc::record {

namespace {

constexpr double nanosecondsPerSecond = 1e9;

} // namespace

ClockTrack::ClockTrack(double sampleRate, std::int64_t startSample, Memory memory)
    : sampleRate_(sampleRate)
    , startSample_(startSample)
    , memory_(memory)
{}

void ClockTrack::add(ClockPoint point)
{
    if (!points_.empty() &&
        (point.hostTimeNs <= points_.back().hostTimeNs || point.samplePosition <= points_.back().samplePosition)) {
        return;
    }
    if (!points_.empty() && point.hostTimeNs - points_.back().hostTimeNs < memory_.spacingNs) {
        return;
    }
    points_.push_back(point);
    while (points_.size() > 2 && point.hostTimeNs - points_[1].hostTimeNs > memory_.windowNs) {
        points_.pop_front();
    }
}

std::int64_t ClockTrack::extrapolate(const ClockPoint& from, std::int64_t hostTimeNs) const
{
    const double seconds = static_cast<double>(hostTimeNs - from.hostTimeNs) / nanosecondsPerSecond;
    return from.samplePosition + std::llround(seconds * sampleRate_) - startSample_;
}

std::int64_t ClockTrack::takePosition(std::int64_t hostTimeNs) const
{
    assert(!points_.empty());
    // The first point after the instant.
    const auto after = std::ranges::upper_bound(points_, hostTimeNs, {}, &ClockPoint::hostTimeNs);
    if (after == points_.begin()) {
        return extrapolate(points_.front(), hostTimeNs);
    }
    const ClockPoint& before = *std::prev(after);
    if (after == points_.end()) {
        return extrapolate(before, hostTimeNs);
    }
    const double fraction = static_cast<double>(hostTimeNs - before.hostTimeNs) /
        static_cast<double>(after->hostTimeNs - before.hostTimeNs);
    const double samples = fraction * static_cast<double>(after->samplePosition - before.samplePosition);
    return before.samplePosition + std::llround(samples) - startSample_;
}

} // namespace gc::record
