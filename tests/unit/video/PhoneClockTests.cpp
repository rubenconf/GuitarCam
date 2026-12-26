// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/video/PhoneClock.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstdlib>
#include <random>

using gc::video::PhoneClock;

namespace {

constexpr std::int64_t second = 1'000'000; // of the phone's clock
constexpr std::int64_t difference = 5'000'000'000'000;

/// The PC's time at a moment of the phone, whose clock runs `ppm` fast.
std::int64_t truth(std::int64_t phoneUs, std::int64_t ppm = 0)
{
    return difference + (phoneUs * 1'000) - (phoneUs * ppm / 1'000);
}

} // namespace

TEST_CASE("A question that went and came in the same time gives the exact difference", "[video][phone][clock]")
{
    PhoneClock clock;
    CHECK_FALSE(clock.ready());
    for (int i = 0; i < PhoneClock::exchangesUntilReady; ++i) {
        const std::int64_t sent = i * second / 4;
        clock.add({.sentUs = sent, .hostNs = truth(sent + 2'000), .receivedUs = sent + 4'000});
    }
    REQUIRE(clock.ready());
    CHECK(clock.hostTime(10 * second) == truth(10 * second));
    CHECK(clock.phoneTime(truth(10 * second)) == 10 * second);

    clock.clear();
    CHECK_FALSE(clock.ready());
}

TEST_CASE(
    "On a busy Wi-Fi the clock stays within a few milliseconds, also as the clocks drift", "[video][phone][clock]")
{
    constexpr std::int64_t ppm = 40; // after 10 minutes, 24 ms
    std::mt19937 random{7};
    std::uniform_int_distribution<std::int64_t> usual{1'000, 60'000};
    std::uniform_int_distribution<std::int64_t> quick{1'000, 3'000};
    PhoneClock clock;
    for (std::int64_t sent = 0; sent < 600 * second; sent += second / 2) {
        const bool lucky = random() % 5 == 0;
        const std::int64_t there = lucky ? quick(random) : usual(random);
        const std::int64_t back = lucky ? quick(random) : usual(random);
        clock.add({.sentUs = sent, .hostNs = truth(sent + there, ppm), .receivedUs = sent + there + back});
    }
    for (std::int64_t moment = 0; moment < 600 * second; moment += second / 3) { // also long after it happened
        REQUIRE(std::abs(clock.hostTime(moment) - truth(moment, ppm)) < 5'000'000);
    }
}

TEST_CASE("An answer from before its question is ignored", "[video][phone][clock]")
{
    PhoneClock clock;
    for (int i = 0; i < 10; ++i) {
        clock.add({.sentUs = 10, .hostNs = 0, .receivedUs = 5});
    }
    CHECK_FALSE(clock.ready());
}
