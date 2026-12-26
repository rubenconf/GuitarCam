// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/video/Camera.h"

#include "support/FakeCameraCatalog.h"

#include <catch2/catch_test_macros.hpp>

using gc::video::CameraMode;
using gc::video::FrameRate;
using gc::video::PixelFormat;

TEST_CASE("Frame rates compare as exact fractions", "[video]")
{
    CHECK(FrameRate{.numerator = 60, .denominator = 2} == FrameRate{.numerator = 30, .denominator = 1});
    CHECK(FrameRate{.numerator = 30000, .denominator = 1001} < FrameRate{.numerator = 30, .denominator = 1});
    CHECK(FrameRate{.numerator = 10'000'000, .denominator = 333'333}.reduced().numerator == 10'000'000);
    CHECK(FrameRate{.numerator = 0, .denominator = 0}.perSecond() == 0.0);
    CHECK(FrameRate{.numerator = 25, .denominator = 0}.reduced() == FrameRate{.numerator = 0, .denominator = 1});
}

TEST_CASE("The picker offers each usable mode once, largest first, MJPEG before raw, never H.264", "[video]")
{
    auto camera = gc::test::testCamera();
    camera.modes.push_back(camera.modes.front()); // a driver listing a mode twice
    camera.modes.push_back({.width = 1920,
        .height = 1080,
        .fps = {.numerator = 30, .denominator = 1},
        .format = PixelFormat::H264,
        .formatName = "H264"});
    camera.modes.push_back({.width = 0, .height = 0, .fps = {}, .format = PixelFormat::Nv12, .formatName = "NV12"});
    camera.modes.push_back({.width = 320,
        .height = 240,
        .fps = {.numerator = 30, .denominator = 1},
        .format = PixelFormat::Other,
        .formatName = "Y16 "});

    const auto modes = gc::video::pickerModes(camera);

    REQUIRE(modes.size() == 6);
    CHECK(modes[0].width == 1280);
    CHECK(modes[0].format == PixelFormat::Mjpeg); // 1280×720: MJPEG 30 fps first
    CHECK(modes[1].format == PixelFormat::Yuyv422);
    CHECK(modes[1].fps == FrameRate{.numerator = 10, .denominator = 1});
    CHECK(modes[2].width == 640);
    CHECK(modes[2].height == 480);
    CHECK(modes[2].format == PixelFormat::Mjpeg);
    CHECK(modes[5].height == 360);
    CHECK(modes[5].format == PixelFormat::Yuyv422);
}

TEST_CASE("Compressed modes are MJPEG and H.264", "[video]")
{
    CHECK(CameraMode{.width = 1, .height = 1, .fps = {}, .format = PixelFormat::Mjpeg, .formatName = {}}.compressed());
    CHECK_FALSE(
        CameraMode{.width = 1, .height = 1, .fps = {}, .format = PixelFormat::Nv12, .formatName = {}}.compressed());
}
