// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The frame rate asked of a DirectShow camera. FFmpeg's dshow input accepts a mode only when the frame duration it
// works out from the option is inside the camera's range, and most cameras offer a single duration at their top speed.

#include "adapters/ffmpeg/capture/DshowFrameRate.h"

// FFmpeg's headers are C without extern "C" guards.
extern "C" {
#include <libavutil/parseutils.h>
#include <libavutil/rational.h>
}

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstdint>
#include <string>

namespace {

/// The frame duration (100 ns units) libavdevice/dshow.c derives from the option.
std::int64_t durationAskedFor(const std::string& option)
{
    AVRational rate{};
    REQUIRE(av_parse_video_rate(&rate, option.c_str()) >= 0);
    return std::int64_t{rate.den} * 10'000'000 / rate.num;
}

} // namespace

TEST_CASE("FFmpeg asks a DirectShow camera for exactly the frame duration it offers", "[ffmpeg][capture]")
{
    // 120, 90, 60, 59.94, 50, 30, 29.97, 25, 24, 20, 15, 10, 7.5 and 5 fps, as drivers round them.
    const std::uint32_t duration =
        GENERATE(83'333U, 111'111U, 166'666U, 166'667U, 166'833U, 200'000U, 333'330U, 333'333U, 333'334U, 333'667U,
            400'000U, 416'666U, 416'667U, 500'000U, 666'666U, 666'667U, 1'000'000U, 1'333'333U, 2'000'000U);
    const auto offered = gc::video::FrameRate{.numerator = 10'000'000, .denominator = duration}.reduced();

    CAPTURE(duration);
    CHECK(durationAskedFor(gc::adapters::dshowFrameRate(offered)) == duration);
}

TEST_CASE("A DirectShow camera is asked for a plain rate too", "[ffmpeg][capture]")
{
    CHECK(durationAskedFor(gc::adapters::dshowFrameRate({.numerator = 30, .denominator = 1})) == 333'333);
}
