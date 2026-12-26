// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/ffmpeg/capture/FfmpegPreviewDecoder.h"

#include "support/TestFrames.h"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace {

gc::video::CameraMode modeOf(gc::video::PixelFormat format, std::uint32_t width, std::uint32_t height)
{
    return {.width = width,
        .height = height,
        .fps = {.numerator = 30, .denominator = 1},
        .format = format,
        .formatName = format == gc::video::PixelFormat::Mjpeg ? "MJPG" : "YUYV"};
}

/// True when every pixel is within `tolerance` of B, G, R and fully opaque.
bool allPixels(const gc::video::PreviewFrame& frame, int blue, int green, int red, int tolerance)
{
    for (std::size_t i = 0; i + 3 < frame.pixels.size(); i += 4) {
        if (std::abs(frame.pixels[i] - blue) > tolerance || std::abs(frame.pixels[i + 1] - green) > tolerance ||
            std::abs(frame.pixels[i + 2] - red) > tolerance || frame.pixels[i + 3] != 255) {
            return false;
        }
    }
    return !frame.pixels.empty();
}

} // namespace

TEST_CASE("Raw YUYV frames become BGRA images in the right colours", "[ffmpeg][preview]")
{
    gc::adapters::FfmpegPreviewDecoder decoder;
    REQUIRE(decoder.configure(modeOf(gc::video::PixelFormat::Yuyv422, 64, 48)).has_value());
    gc::video::PreviewFrame frame;

    // Limited-range BT.601 primaries: pure red is Y 81, Cb 90, Cr 240; white is Y 235.
    REQUIRE(decoder.decode(gc::test::yuyvFrame(64, 48, 81, 90, 240), 640, 480, frame).has_value());
    CHECK(frame.width == 64); // never scaled up
    CHECK(frame.height == 48);
    CHECK(frame.pixels.size() == std::size_t{64} * 48 * 4);
    CHECK(allPixels(frame, 0, 0, 255, 3));

    REQUIRE(decoder.decode(gc::test::yuyvFrame(64, 48, 235, 128, 128), 640, 480, frame).has_value());
    CHECK(allPixels(frame, 255, 255, 255, 2));
}

TEST_CASE("MJPEG frames are decoded and scaled down with their aspect ratio", "[ffmpeg][preview]")
{
    gc::adapters::FfmpegPreviewDecoder decoder;
    REQUIRE(decoder.configure(modeOf(gc::video::PixelFormat::Mjpeg, 1280, 720)).has_value());
    gc::video::PreviewFrame frame;
    // Full-range JPEG green: Y 150, Cb 44, Cr 21.
    REQUIRE(decoder.decode(gc::test::jpegFrame(1280, 720, 150, 44, 21), 640, 640, frame).has_value());
    CHECK(frame.width == 640);
    CHECK(frame.height == 360);
    CHECK(allPixels(frame, 0, 255, 0, 6));
}

TEST_CASE("Damaged or short frames are reported and the next frame still decodes", "[ffmpeg][preview]")
{
    gc::adapters::FfmpegPreviewDecoder decoder;
    gc::video::PreviewFrame frame;

    SECTION("MJPEG")
    {
        REQUIRE(decoder.configure(modeOf(gc::video::PixelFormat::Mjpeg, 64, 48)).has_value());
        gc::video::CameraPacket garbage;
        garbage.data.assign(500, std::byte{0x42});
        const auto damaged = decoder.decode(garbage, 640, 480, frame);
        REQUIRE_FALSE(damaged.has_value());
        CHECK(damaged.error().code == gc::ErrorCode::DataLoss);
        CHECK(decoder.decode(gc::test::jpegFrame(64, 48, 128, 128, 128), 640, 480, frame).has_value());
    }
    SECTION("raw")
    {
        REQUIRE(decoder.configure(modeOf(gc::video::PixelFormat::Yuyv422, 64, 48)).has_value());
        auto shortFrame = gc::test::yuyvFrame(64, 48, 16, 128, 128);
        shortFrame.data.resize(100);
        const auto damaged = decoder.decode(shortFrame, 640, 480, frame);
        REQUIRE_FALSE(damaged.has_value());
        CHECK(damaged.error().code == gc::ErrorCode::DataLoss);
        CHECK(decoder.decode(gc::test::yuyvFrame(64, 48, 16, 128, 128), 640, 480, frame).has_value());
        CHECK(allPixels(frame, 0, 0, 0, 2));
    }
}

TEST_CASE("Formats the preview cannot show are refused when configuring", "[ffmpeg][preview]")
{
    gc::adapters::FfmpegPreviewDecoder decoder;
    const auto h264 = decoder.configure(modeOf(gc::video::PixelFormat::H264, 640, 480));
    REQUIRE_FALSE(h264.has_value());
    CHECK(h264.error().code == gc::ErrorCode::Unimplemented);
}
