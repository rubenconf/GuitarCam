// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/video/PhoneClock.h"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdlib>

namespace gc::video {

namespace {

constexpr std::int64_t nanosecondsPerMicrosecond = 1'000;
constexpr std::int64_t periodUs = 4'000'000;
/// More than a day of exchanges.
constexpr std::size_t periodsKept = 25'000;
/// How fast two clocks may drift apart: 100 µs per second, more than any phone or PC does.
constexpr std::int64_t driftNsPerMs = 100;

} // namespace

void PhoneClock::add(const ClockExchange& exchange)
{
    if (exchange.receivedUs < exchange.sentUs) {
        return;
    }
    const std::int64_t tripUs = exchange.receivedUs - exchange.sentUs;
    const std::int64_t middleUs = exchange.sentUs + (tripUs / 2);
    const Best found{.sinceUs = middleUs,
        .middleUs = middleUs,
        .halfTripNs = tripUs * nanosecondsPerMicrosecond / 2,
        .offsetNs = exchange.hostNs - (middleUs * nanosecondsPerMicrosecond)};
    exchanges_ = std::min(exchanges_ + 1, exchangesUntilReady);
    if (best_.empty() || middleUs - best_.back().sinceUs >= periodUs) {
        best_.push_back(found);
        if (best_.size() > periodsKept) {
            best_.pop_front();
        }
    } else if (found.halfTripNs < best_.back().halfTripNs) {
        const std::int64_t since = best_.back().sinceUs;
        best_.back() = found;
        best_.back().sinceUs = since;
    }
}

void PhoneClock::clear()
{
    best_.clear();
    exchanges_ = 0;
}

std::int64_t PhoneClock::offsetAt(std::int64_t phoneUs) const
{
    assert(!best_.empty());
    const auto error = [phoneUs](const Best& best) {
        return best.halfTripNs + (std::abs(phoneUs - best.middleUs) / 1'000 * driftNsPerMs);
    };
    return std::ranges::min_element(best_, {}, error)->offsetNs;
}

std::int64_t PhoneClock::hostTime(std::int64_t phoneUs) const
{
    return (phoneUs * nanosecondsPerMicrosecond) + offsetAt(phoneUs);
}

std::int64_t PhoneClock::phoneTime(std::int64_t hostNs) const
{
    assert(!best_.empty());
    const std::int64_t about = (hostNs - best_.back().offsetNs) / nanosecondsPerMicrosecond;
    return (hostNs - offsetAt(about)) / nanosecondsPerMicrosecond;
}

} // namespace gc::video
