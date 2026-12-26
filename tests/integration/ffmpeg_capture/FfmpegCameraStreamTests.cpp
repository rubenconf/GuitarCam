// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// FfmpegCameraStream over libavdevice. Without a camera (CI) the stream reads recorded frames (`file:`); the real
// webcam test is hidden ([.camera]) and keeps no image.

#include "adapters/ffmpeg/capture/FfmpegCameraStream.h"

#include "adapters/ffmpeg/capture/FfmpegPreviewDecoder.h"
#include "core/video/CameraPreview.h"
#include "core/video/FrameBuffer.h"
#include "core/video/VideoCapture.h"
#include "support/TemporaryDirectory.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

namespace {

const gc::video::CameraMode testPattern{.width = 320,
    .height = 240,
    .fps = {.numerator = 30, .denominator = 1},
    .format = gc::video::PixelFormat::Yuyv422,
    .formatName = "YUYV"};
constexpr std::size_t frameBytes = std::size_t{320} * 240 * 2;

/// Ten raw YUYV frames as a camera would send them, frame i filled with byte i.
std::string recordedFrames(const gc::test::TemporaryDirectory& folder)
{
    const auto path = folder.path() / "frames.yuyv";
    std::ofstream file{path, std::ios::binary};
    for (int frame = 0; frame < 10; ++frame) {
        const std::vector<char> bytes(frameBytes, static_cast<char>(frame));
        file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    }
    return "file:" + path.string();
}

} // namespace

TEST_CASE("Recorded raw frames are delivered whole, in order, with rising timestamps", "[ffmpeg][capture]")
{
    const gc::test::TemporaryDirectory folder;
    gc::adapters::FfmpegCameraStream stream;
    REQUIRE(stream.open(recordedFrames(folder), testPattern).has_value());

    gc::video::CameraPacket packet;
    for (int i = 0; i < 10; ++i) {
        REQUIRE(stream.read(packet).has_value());
        REQUIRE(packet.data.size() == frameBytes);
        CHECK(packet.data.front() == static_cast<std::byte>(i));
        CHECK(packet.deviceTimeUs == (i * 1'000'000 + 15) / 30); // 30 fps in microseconds, rounded
    }
    const auto end = stream.read(packet);
    REQUIRE_FALSE(end.has_value());
    CHECK(end.error().code == gc::ErrorCode::Unavailable); // a camera that stops sending
}

TEST_CASE("Capture reports a stream that ends as a lost camera", "[ffmpeg][capture]")
{
    const gc::test::TemporaryDirectory folder;
    gc::adapters::FfmpegCameraStream stream;
    gc::video::VideoCapture capture{stream};
    capture.start(recordedFrames(folder), testPattern);
    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (capture.status() != gc::video::CaptureStatus::Lost && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(5ms);
    }
    CHECK(capture.status() == gc::video::CaptureStatus::Lost);
    CHECK(capture.stats().frames == 10);
    gc::video::VideoCapture::Frame frame;
    REQUIRE(capture.takeNewest(frame, 10ms));
    CHECK(frame.packet.data.front() == std::byte{9});
}

TEST_CASE("A camera that does not exist is not found", "[ffmpeg][capture]")
{
    gc::adapters::FfmpegCameraStream stream;
#ifdef _WIN32
    const auto opened = stream.open("@device_pnp_\\\\?\\no#such#camera", testPattern);
#else
    const auto opened = stream.open("/dev/video-guitarcam-none", testPattern);
#endif
    REQUIRE_FALSE(opened.has_value());
    CHECK((opened.error().code == gc::ErrorCode::NotFound || opened.error().code == gc::ErrorCode::Unavailable));
}

TEST_CASE("A camera that does not open says what FFmpeg found", "[ffmpeg][capture]")
{
    gc::adapters::FfmpegCameraStream stream;
    const auto opened = stream.open("no-such-camera", testPattern);
    REQUIRE_FALSE(opened.has_value());
    CHECK(opened.error().message.contains(" (")); // not only the bare "I/O error" of every DirectShow failure
}

TEST_CASE("The webcam's frames reach the preview at the view size", "[.camera]")
{
    // The pixels are only measured, never stored (privacy).
    gc::adapters::FfmpegCameraStream stream;
    gc::adapters::FfmpegPreviewDecoder decoder;
    gc::video::FrameBuffer buffer;
    gc::video::VideoCapture capture{stream};
    gc::video::CameraPreview preview{capture, decoder, buffer};
    const gc::video::CameraMode mjpeg{.width = 1280,
        .height = 720,
        .fps = {.numerator = 30, .denominator = 1},
        .format = gc::video::PixelFormat::Mjpeg,
        .formatName = "MJPG"};
    buffer.setViewSize(640, 400);
    capture.start("/dev/video0", mjpeg);
    REQUIRE(preview.start(mjpeg).has_value());

    gc::video::PreviewFrame frame;
    int shown = 0;
    const auto end = std::chrono::steady_clock::now() + 3s;
    while (std::chrono::steady_clock::now() < end) {
        if (buffer.take(frame)) {
            ++shown;
            CHECK(frame.width == 640);
            CHECK(frame.height == 360);
        }
        std::this_thread::sleep_for(33ms); // the UI's 30 Hz refresh
    }
    CHECK(capture.status() == gc::video::CaptureStatus::Running);
    CHECK(shown > 20);
    CHECK(preview.damaged() == 0);
    WARN("camera " << capture.stats().measuredFps << " fps, preview frames " << shown << " in 3 s");
    preview.stop();
    capture.stop();
}

TEST_CASE("The webcam delivers frames in its chosen mode", "[.camera]")
{
    gc::adapters::FfmpegCameraStream stream;
    gc::video::VideoCapture capture{stream};
    const gc::video::CameraMode mjpeg{.width = 1280,
        .height = 720,
        .fps = {.numerator = 30, .denominator = 1},
        .format = gc::video::PixelFormat::Mjpeg,
        .formatName = "MJPG"};
    capture.start("/dev/video0", mjpeg);
    std::this_thread::sleep_for(3s);
    INFO("measured fps " << capture.stats().measuredFps);
    CHECK(capture.status() == gc::video::CaptureStatus::Running);
    CHECK(capture.stats().frames > 10);
    capture.stop();
}
