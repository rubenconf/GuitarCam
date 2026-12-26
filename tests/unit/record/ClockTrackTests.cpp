// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/ClockTrack.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>

using gc::ClockPoint;
using gc::record::ClockTrack;

namespace {

constexpr double rate = 48'000.0;
constexpr std::int64_t start = 4'800;        // S0
constexpr std::int64_t blockNs = 10'000'000; // 480 samples at 48 kHz
constexpr std::int64_t firstNs = 5'000'000'000;

} // namespace

TEST_CASE("At a block start the position is that block's sample", "[record][clock]")
{
    ClockTrack track{rate, start, {}};
    for (std::int64_t block = 0; block < 10; ++block) {
        track.add({.samplePosition = start + (block * 480), .hostTimeNs = firstNs + (block * blockNs)});
    }
    CHECK(track.takePosition(firstNs) == 0);
    CHECK(track.takePosition(firstNs + (3 * blockNs)) == 1'440);
}

TEST_CASE("Between two blocks the position is interpolated", "[record][clock]")
{
    ClockTrack track{rate, start, {}};
    track.add({.samplePosition = start, .hostTimeNs = firstNs});
    track.add({.samplePosition = start + 480, .hostTimeNs = firstNs + blockNs});
    CHECK(track.takePosition(firstNs + (blockNs / 4)) == 120);
}

TEST_CASE("The device clock's drift against the host clock is followed", "[record][clock]")
{
    // The device runs 0.1 % fast: 480 samples every 9.99 ms of host time. After 1000 blocks (about 10 s) the nominal
    // rate would be 480 samples (10 ms) off.
    ClockTrack track{rate, start, {}};
    constexpr std::int64_t fastBlockNs = 9'990'000;
    for (std::int64_t block = 0; block <= 1'000; ++block) {
        track.add({.samplePosition = start + (block * 480), .hostTimeNs = firstNs + (block * fastBlockNs)});
    }
    CHECK(track.takePosition(firstNs + (1'000 * fastBlockNs)) == 480'000);
    CHECK(track.takePosition(firstNs + (500 * fastBlockNs) + (fastBlockNs / 2)) == 240'240);
}

TEST_CASE("Outside the known blocks the nominal rate carries the nearest one", "[record][clock]")
{
    ClockTrack track{rate, start, {}};
    track.add({.samplePosition = start, .hostTimeNs = firstNs});
    track.add({.samplePosition = start + 480, .hostTimeNs = firstNs + blockNs});
    CHECK(track.takePosition(firstNs + (3 * blockNs)) == 1'440); // after the last block
    CHECK(track.takePosition(firstNs - blockNs) == -480);        // before the take started
}

TEST_CASE("A block whose host time goes backwards is ignored", "[record][clock]")
{
    ClockTrack track{rate, start, {}};
    track.add({.samplePosition = start, .hostTimeNs = firstNs});
    track.add({.samplePosition = start + 480, .hostTimeNs = firstNs - 1});
    track.add({.samplePosition = start + 960, .hostTimeNs = firstNs + (2 * blockNs)});
    CHECK(track.takePosition(firstNs + blockNs) == 480);
}

TEST_CASE("Old blocks are forgotten but recent instants stay exact", "[record][clock]")
{
    ClockTrack track{rate, start, {.windowNs = 1'000'000'000, .spacingNs = 0}}; // keep about 1 s
    constexpr std::int64_t fastBlockNs = 9'990'000;
    for (std::int64_t block = 0; block <= 1'000; ++block) {
        track.add({.samplePosition = start + (block * 480), .hostTimeNs = firstNs + (block * fastBlockNs)});
    }
    CHECK(track.size() < 110);
    CHECK(track.takePosition(firstNs + (990 * fastBlockNs)) == 475'200);
}
