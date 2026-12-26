// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/PeakMeter.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <thread>

namespace {

const std::array<float, 4> left{0.1F, -0.7F, 0.3F, 0.0F};
const std::array<float, 4> right{0.2F, 0.2F, -0.25F, 0.1F};

} // namespace

TEST_CASE("The meter keeps the highest absolute sample of each side", "[audio][meter]")
{
    gc::audio::PeakMeter meter;

    meter.measure(left, right);

    const auto peaks = meter.take();
    CHECK(peaks.left == 0.7F);
    CHECK(peaks.right == 0.25F);
}

TEST_CASE("The meter keeps the peak across blocks until it is taken", "[audio][meter]")
{
    gc::audio::PeakMeter meter;
    const std::array<float, 1> quiet{0.05F};

    meter.measure(left, right);
    meter.measure(quiet, quiet);
    const auto first = meter.take();
    const auto second = meter.take();

    CHECK(first.left == 0.7F);
    CHECK(second.left == 0.0F);
    CHECK(second.right == 0.0F);
}

TEST_CASE("Measuring and taking on two threads loses no peak", "[audio][meter][concurrency]")
{
    gc::audio::PeakMeter meter;
    std::atomic<bool> done{false};
    float highest = 0.0F;

    std::thread audio{[&] {
        for (int i = 1; i <= 20'000; ++i) {
            const std::array<float, 1> sample{static_cast<float>(i) / 20'000.0F};
            meter.measure(sample, sample);
        }
        done.store(true, std::memory_order_release);
    }};
    while (!done.load(std::memory_order_acquire)) {
        highest = std::max(highest, meter.take().left);
    }
    audio.join();
    highest = std::max(highest, meter.take().left);

    CHECK(highest == 1.0F);
}
