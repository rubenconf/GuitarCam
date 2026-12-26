// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Learning tests: assumptions about the FFmpeg build we link, checked on every platform.

// FFmpeg's headers are C without extern "C" guards.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavdevice/avdevice.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libswscale/swscale.h>
}

#include <catch2/catch_test_macros.hpp>

namespace {

int majorOf(unsigned version)
{
    return static_cast<int>(AV_VERSION_MAJOR(version));
}

} // namespace

TEST_CASE("The loaded FFmpeg libraries are the FFmpeg 9 majors the headers were compiled for", "[learning]")
{
    CHECK(majorOf(avutil_version()) == LIBAVUTIL_VERSION_MAJOR);
    CHECK(majorOf(avcodec_version()) == LIBAVCODEC_VERSION_MAJOR);
    CHECK(majorOf(avformat_version()) == LIBAVFORMAT_VERSION_MAJOR);
    CHECK(majorOf(avdevice_version()) == LIBAVDEVICE_VERSION_MAJOR);
    CHECK(majorOf(swscale_version()) == LIBSWSCALE_VERSION_MAJOR);

    CHECK(LIBAVUTIL_VERSION_MAJOR == 61);
    CHECK(LIBAVCODEC_VERSION_MAJOR == 63);
    CHECK(LIBAVFORMAT_VERSION_MAJOR == 63);
    CHECK(LIBAVDEVICE_VERSION_MAJOR == 63);
    CHECK(LIBSWSCALE_VERSION_MAJOR == 10);
}

TEST_CASE("FFmpeg can decode MJPEG camera frames", "[learning]")
{
    CHECK(avcodec_find_decoder(AV_CODEC_ID_MJPEG) != nullptr);
}

TEST_CASE("FFmpeg registers the platform's camera input device", "[learning]")
{
    avdevice_register_all();
#ifdef _WIN32
    CHECK(av_find_input_format("dshow") != nullptr);
#else
    CHECK(av_find_input_format("video4linux2") != nullptr);
#endif
}
