// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/Decibels.h"
#include "core/audio/SmoothedGain.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace {

constexpr double rate = 48'000.0;
constexpr std::size_t rampFrames = 960; // 20 ms at 48 kHz

/// Runs `frames` samples of 1.0 through the gain towards `target` and returns the gains applied.
std::vector<float> run(gc::audio::SmoothedGain& gain, float target, std::size_t frames)
{
    std::vector<float> left(frames, 1.0F);
    std::vector<float> right(frames, 1.0F);
    gain.apply(target, left, right);
    CHECK(left == right);
    return left;
}

} // namespace

TEST_CASE("Decibels convert to linear gain and back", "[audio][gain]")
{
    CHECK(gc::audio::dbToGain(0.0F) == 1.0F);
    CHECK_THAT(gc::audio::dbToGain(-6.0F), WithinRel(0.501187F, 1e-5F));
    CHECK_THAT(gc::audio::dbToGain(6.0F), WithinRel(1.995262F, 1e-5F));
    CHECK_THAT(gc::audio::gainToDb(0.5F), WithinAbs(-6.0206, 1e-4));
    CHECK_THAT(gc::audio::gainToDb(gc::audio::dbToGain(-37.5F)), WithinAbs(-37.5, 1e-4));
}

TEST_CASE("The silence level is exactly zero gain", "[audio][gain]")
{
    CHECK(gc::audio::dbToGain(gc::audio::silenceDb) == 0.0F);
    CHECK(gc::audio::dbToGain(-200.0F) == 0.0F);
    CHECK(gc::audio::gainToDb(0.0F) == gc::audio::silenceDb);
    CHECK(gc::audio::gainToDb(1e-9F) == gc::audio::silenceDb);
    CHECK(gc::audio::gainToDb(0.0005F) == gc::audio::silenceDb); // -66 dB is below the floor
}

TEST_CASE("A gain change ramps in a straight line over 20 ms", "[audio][gain]")
{
    gc::audio::SmoothedGain gain{1.0F};
    gain.prepare(rate);

    const auto applied = run(gain, 0.0F, rampFrames + 100);

    CHECK_THAT(applied[0], WithinAbs(1.0 - (1.0 / rampFrames), 1e-6));
    CHECK_THAT(applied[(rampFrames / 2) - 1], WithinAbs(0.5, 1e-4));
    CHECK(applied[rampFrames - 1] == 0.0F);
    CHECK(std::ranges::all_of(applied.begin() + rampFrames, applied.end(), [](float g) { return g == 0.0F; }));
    for (std::size_t i = 1; i < rampFrames; ++i) {
        CHECK_THAT(applied[i - 1] - applied[i], WithinAbs(1.0 / rampFrames, 1e-5)); // no step larger than the slope
    }
}

TEST_CASE("A ramp continues across blocks of any size", "[audio][gain]")
{
    gc::audio::SmoothedGain whole{0.0F};
    gc::audio::SmoothedGain pieces{0.0F};
    whole.prepare(rate);
    pieces.prepare(rate);

    const auto reference = run(whole, 1.0F, 1'200);
    std::vector<float> joined;
    for (const std::size_t frames : std::array<std::size_t, 6>{1, 7, 128, 500, 64, 500}) {
        const auto part = run(pieces, 1.0F, frames);
        joined.insert(joined.end(), part.begin(), part.end());
    }

    REQUIRE(joined.size() == reference.size());
    for (std::size_t i = 0; i < joined.size(); ++i) {
        CHECK_THAT(joined[i], WithinAbs(reference[i], 1e-6));
    }
}

TEST_CASE("A new target during a ramp starts a new ramp from where the gain is", "[audio][gain]")
{
    gc::audio::SmoothedGain gain{1.0F};
    gain.prepare(rate);
    run(gain, 0.0F, rampFrames / 2);
    const float halfway = gain.current();

    const auto back = run(gain, 1.0F, rampFrames);

    CHECK_THAT(halfway, WithinAbs(0.5, 1e-4));
    CHECK_THAT(back[0] - halfway, WithinAbs(0.5 / rampFrames, 1e-6));
    CHECK(back.back() == 1.0F);
}

TEST_CASE("Preparing jumps to the target without a ramp", "[audio][gain]")
{
    gc::audio::SmoothedGain gain{1.0F};
    gain.prepare(rate);
    run(gain, 0.25F, 10);

    gain.prepare(rate);
    const auto applied = run(gain, 0.25F, 4);

    CHECK(std::ranges::all_of(applied, [](float g) { return g == 0.25F; }));
}
