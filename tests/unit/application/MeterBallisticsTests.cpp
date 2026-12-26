// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/MeterBallistics.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using Catch::Matchers::WithinAbs;
using gc::application::MeterBallistics;

namespace {

constexpr double tick = 1.0 / 30.0; // the UI polls at 30 Hz

} // namespace

TEST_CASE("The meter rises at once to a new peak", "[application][meter]")
{
    MeterBallistics meter;

    const auto reading = meter.update(0.5F, tick);

    CHECK_THAT(reading.levelDb, WithinAbs(-6.02, 0.01));
    CHECK_THAT(reading.holdDb, WithinAbs(-6.02, 0.01));
    CHECK_FALSE(reading.clipped);
}

TEST_CASE("The meter falls steadily after the signal stops", "[application][meter]")
{
    MeterBallistics meter;
    meter.update(1.0F / 2.0F, tick);

    const auto afterHalfSecond = [&] {
        gc::application::MeterReading last;
        for (int i = 0; i < 15; ++i) {
            last = meter.update(0.0F, tick);
        }
        return last;
    }();

    CHECK_THAT(afterHalfSecond.levelDb, WithinAbs(-6.02 - (MeterBallistics::decayDbPerSecond * 0.5), 0.01));
}

TEST_CASE("The meter never falls below its floor", "[application][meter]")
{
    MeterBallistics meter;
    meter.update(1.0F, tick);

    const auto reading = meter.update(0.0F, 100.0);

    CHECK(reading.levelDb == MeterBallistics::floorDb);
}

TEST_CASE("The peak-hold mark stays for 1.5 s, then follows the bar", "[application][meter]")
{
    MeterBallistics meter;
    meter.update(0.5F, tick);

    const auto held = meter.update(0.0F, 1.0);
    const auto released = meter.update(0.0F, 0.6);

    CHECK_THAT(held.holdDb, WithinAbs(-6.02, 0.01));
    CHECK(released.holdDb == released.levelDb);
}

TEST_CASE("A full-scale peak shows clip for 2 s", "[application][meter]")
{
    MeterBallistics meter;

    CHECK(meter.update(1.0F, tick).clipped);
    CHECK(meter.update(0.1F, 1.9).clipped);
    CHECK_FALSE(meter.update(0.1F, 0.2).clipped);
}
