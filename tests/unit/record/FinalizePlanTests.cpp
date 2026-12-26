// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/FinalizePlan.h"

#include <catch2/catch_test_macros.hpp>

using gc::record::FinalizeRequest;
using gc::record::planFinalize;

namespace {

// Lout 240, Lin 192, chain 64 at 48 kHz: Di 496, Dd 432, Dv 240.
FinalizeRequest takeWithCamera(std::int64_t firstPosition)
{
    return {.sampleRate = 48'000.0,
        .video = gc::record::VideoInput{.file = "take_video.mkv",
            .delay = 240,
            .firstPosition = firstPosition,
            .fpsNumerator = 30,
            .fpsDenominator = 1},
        .mix = {{.file = "instrument.wav", .delay = 496}},
        .output = "take.mp4"};
}

} // namespace

TEST_CASE("With a camera the audio is moved to the untouched video", "[record][finalize]")
{
    const auto plan = planFinalize(takeWithCamera(0));
    REQUIRE(plan.has_value());
    REQUIRE(plan->mix.size() == 1);
    CHECK(plan->mix[0].file == "instrument.wav");
    CHECK(plan->mix[0].shift == 240 - 496); // the instrument is later than the picture: its start is cut
    CHECK(plan->video->file == "take_video.mkv");
    CHECK(plan->output == "take.mp4");
}

TEST_CASE("The video's first frame is its time 0, so a late first frame moves the audio earlier", "[record][finalize]")
{
    // First frame 100 ms (4'800 samples) into the take.
    const auto plan = planFinalize(takeWithCamera(4'800));
    REQUIRE(plan.has_value());
    CHECK(plan->mix[0].shift == 240 - 4'800 - 496);
}

TEST_CASE("What a video has from before the take is cut, and the audio keeps its place", "[record][finalize][phone]")
{
    const auto plan = planFinalize(takeWithCamera(-4'800));
    REQUIRE(plan.has_value());
    CHECK(plan->video->leadIn == 4'800);
    CHECK(plan->mix[0].shift == 240 - 496);
}

TEST_CASE("A stream earlier than the reference gets silence in front", "[record][finalize]")
{
    auto request = takeWithCamera(0);
    request.video->delay = 4'080; // camera offset 80 ms
    const auto plan = planFinalize(request);
    REQUIRE(plan.has_value());
    CHECK(plan->mix[0].shift == 4'080 - 496);
}

TEST_CASE("Without a camera the backing is the reference", "[record][finalize]")
{
    const FinalizeRequest request{.sampleRate = 44'100.0,
        .video = std::nullopt,
        .mix = {{.file = "instrument.wav", .delay = 496}, {.file = "backing.wav", .delay = 0}},
        .output = "take.mp4"};
    const auto plan = planFinalize(request);
    REQUIRE(plan.has_value());
    CHECK_FALSE(plan->video.has_value());
    CHECK(plan->mix[0].shift == -496);
    CHECK(plan->mix[1].shift == 0);
    CHECK(plan->sampleRate == 44'100.0);
}

TEST_CASE("Without a camera or a backing the instrument is its own reference", "[record][finalize]")
{
    const FinalizeRequest request{
        .sampleRate = 48'000.0, .video = std::nullopt, .mix = {{.file = "instrument.wav", .delay = 496}}, .output = {}};
    const auto plan = planFinalize(request);
    REQUIRE(plan.has_value());
    CHECK(plan->mix[0].shift == 0);
}

TEST_CASE("Nothing to mix is no plan", "[record][finalize]")
{
    CHECK_FALSE(planFinalize(FinalizeRequest{}).has_value());
}
