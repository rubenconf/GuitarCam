// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/video/CameraPreview.h"

#include "core/video/FrameBuffer.h"
#include "core/video/VideoCapture.h"
#include "support/FakeCameraCatalog.h"
#include "support/FakeCameraStream.h"
#include "support/FakePreviewDecoder.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <functional>
#include <thread>

using gc::video::PreviewFrame;
using namespace std::chrono_literals;

namespace {

bool eventually(const std::function<bool()>& condition, std::chrono::milliseconds timeout = 2s)
{
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (condition()) {
            return true;
        }
        std::this_thread::sleep_for(1ms);
    }
    return condition();
}

const auto mode = gc::test::testCamera().modes.front();

/// A capture, a preview and the buffer between them, running on a fake camera.
struct Pipeline {
    gc::test::FakeCameraStream stream;
    gc::test::FakePreviewDecoder decoder;
    gc::video::FrameBuffer buffer;
    gc::video::VideoCapture capture{stream};
    gc::video::CameraPreview preview{capture, decoder, buffer};

    Pipeline()
    {
        capture.start("cam", mode);
        REQUIRE(preview.start(mode).has_value());
    }
};

} // namespace

TEST_CASE("The frame buffer hands over only frames the UI has not seen", "[video][preview]")
{
    gc::video::FrameBuffer buffer;
    PreviewFrame published{.width = 2, .height = 1, .pixels = {1, 2, 3, 4, 5, 6, 7, 8}, .number = 7};
    PreviewFrame shown;
    CHECK_FALSE(buffer.take(shown));
    buffer.publish(published);
    CHECK_FALSE(buffer.waitUntilTaken(1ms));
    REQUIRE(buffer.take(shown));
    CHECK(shown.number == 7);
    CHECK(shown.pixels.size() == 8);
    CHECK(buffer.waitUntilTaken(1ms));
    CHECK_FALSE(buffer.take(shown)); // nothing new

    buffer.publish(published);
    buffer.clear();
    CHECK_FALSE(buffer.take(shown));

    buffer.close();
    CHECK_FALSE(buffer.waitUntilTaken(1ms));
}

TEST_CASE("The preview decodes the newest frame once the UI took the last one", "[video][preview]")
{
    Pipeline pipeline;
    pipeline.stream.frames(1);
    PreviewFrame shown;
    REQUIRE(eventually([&] { return pipeline.buffer.take(shown); }));
    CHECK(shown.number == 1);
    CHECK(shown.width == 4);

    SECTION("frames that arrive while the UI is not looking are skipped, not queued")
    {
        pipeline.stream.frames(1);
        REQUIRE(eventually([&] { return pipeline.decoder.decodes() == 2; }));
        pipeline.stream.frames(5); // the UI has not taken frame 2: nothing more is decoded
        REQUIRE(eventually([&] { return pipeline.capture.stats().frames == 7; }));
        std::this_thread::sleep_for(50ms);
        CHECK(pipeline.decoder.decodes() == 2);
        REQUIRE(pipeline.buffer.take(shown));
        CHECK(shown.number == 2);
        REQUIRE(eventually([&] { return pipeline.buffer.take(shown); }));
        CHECK(shown.number == 7); // straight to the newest
        CHECK(pipeline.decoder.decodes() == 3);
    }
    SECTION("frames are decoded at the size the UI draws them")
    {
        pipeline.buffer.setViewSize(800, 450);
        pipeline.stream.frames(1);
        REQUIRE(eventually([&] { return pipeline.buffer.take(shown); }));
        CHECK(pipeline.decoder.lastMaxWidth() == 800);
        CHECK(pipeline.decoder.lastMaxHeight() == 450);
    }
}

TEST_CASE("Damaged frames are counted and skipped", "[video][preview]")
{
    Pipeline pipeline;
    pipeline.stream.frames(1, 100);
    PreviewFrame shown;
    REQUIRE(eventually([&] { return pipeline.buffer.take(shown); }));
    CHECK(pipeline.decoder.lastMaxWidth() == gc::video::CameraPreview::defaultWidth);
    pipeline.stream.damagedFrame();
    REQUIRE(eventually([&] { return pipeline.preview.damaged() == 1; }));
    pipeline.stream.frames(1);
    REQUIRE(eventually([&] { return pipeline.buffer.take(shown); }));
    CHECK(shown.number == 3);
}

TEST_CASE("A format the preview cannot show is refused at start", "[video][preview]")
{
    gc::test::FakeCameraStream stream;
    gc::test::FakePreviewDecoder decoder;
    gc::video::FrameBuffer buffer;
    gc::video::VideoCapture capture{stream};
    gc::video::CameraPreview preview{capture, decoder, buffer};
    auto h264 = mode;
    h264.format = gc::video::PixelFormat::H264;
    const auto started = preview.start(h264);
    REQUIRE_FALSE(started.has_value());
    CHECK(started.error().code == gc::ErrorCode::Unimplemented);
    preview.stop();
}

TEST_CASE("Stopping the preview while it waits returns promptly", "[video][preview]")
{
    Pipeline pipeline;
    const auto before = std::chrono::steady_clock::now();
    pipeline.preview.stop();
    pipeline.capture.stop();
    CHECK(std::chrono::steady_clock::now() - before < 500ms);
}
