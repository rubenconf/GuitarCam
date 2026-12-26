// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/video/VideoCapture.h"

#include "support/FakeCameraCatalog.h"
#include "support/FakeCameraStream.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <thread>

using gc::video::CaptureStatus;
using gc::video::VideoCapture;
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

/// A clock where each reading is one frame at 30 fps after the previous one.
VideoCapture::Clock thirtyFps()
{
    auto now = std::make_shared<std::atomic<std::int64_t>>(0);
    return [now] { return now->fetch_add(33'333'334) + 33'333'334; };
}

const auto mode = gc::test::testCamera().modes.front();

} // namespace

TEST_CASE("Capture opens the camera in the chosen mode and hands the newest frame to the preview", "[video][capture]")
{
    gc::test::FakeCameraStream stream;
    VideoCapture capture{stream, thirtyFps()};
    capture.start("/dev/video0", mode);
    CHECK(eventually([&] { return capture.status() == CaptureStatus::Running; }));
    CHECK(stream.openedId() == "/dev/video0");
    CHECK(stream.openedMode() == mode);

    stream.frames(3, 640);
    REQUIRE(eventually([&] { return capture.stats().frames == 3; }));
    VideoCapture::Frame frame;
    REQUIRE(capture.takeNewest(frame, 100ms));
    CHECK(frame.number == 3); // only the newest is kept
    CHECK(frame.packet.data.size() == 640);
    CHECK(frame.arrivalNs == 3 * 33'333'334);
    CHECK_FALSE(capture.takeNewest(frame, 10ms)); // nothing new since

    capture.stop();
    CHECK(capture.status() == CaptureStatus::Stopped);
    CHECK(stream.closes() >= 1);
}

TEST_CASE("Capture measures the frame rate over the last second", "[video][capture]")
{
    gc::test::FakeCameraStream stream;
    VideoCapture capture{stream, thirtyFps()};
    capture.start("cam", mode);
    stream.frames(45);
    REQUIRE(eventually([&] { return capture.stats().frames == 45; }));
    CHECK(capture.stats().measuredFps == 30.0);
}

TEST_CASE("A camera that cannot be opened is reported with the reason", "[video][capture]")
{
    gc::test::FakeCameraStream stream;
    stream.failOpen(gc::Error{.code = gc::ErrorCode::Unavailable, .message = "in use", .context = "cam"});
    VideoCapture capture{stream};
    capture.start("cam", mode);
    REQUIRE(eventually([&] { return capture.status() == CaptureStatus::OpenFailed; }));
    REQUIRE(capture.error().has_value());
    CHECK(capture.error().value().code == gc::ErrorCode::Unavailable);

    SECTION("starting again clears the failure")
    {
        stream.failOpen(std::nullopt);
        capture.start("cam", mode);
        CHECK(eventually([&] { return capture.status() == CaptureStatus::Running; }));
        CHECK_FALSE(capture.error().has_value());
    }
}

TEST_CASE("A camera that stops sending counts as lost", "[video][capture]")
{
    gc::test::FakeCameraStream stream;
    VideoCapture capture{stream};
    capture.start("cam", mode);
    stream.frames(2);

    SECTION("unplugged")
    {
        stream.failRead(gc::Error{.code = gc::ErrorCode::Unavailable, .message = "gone", .context = {}});
        REQUIRE(eventually([&] { return capture.status() == CaptureStatus::Lost; }));
        CHECK(capture.error().value().code == gc::ErrorCode::Unavailable);
    }
    SECTION("silent for several seconds")
    {
        const gc::Error late{.code = gc::ErrorCode::DeadlineExceeded, .message = "late", .context = {}};
        stream.failRead(late, VideoCapture::lateFramesUntilLost - 1);
        stream.frames(1); // a dark scene: late, but alive
        REQUIRE(eventually([&] { return capture.stats().frames == 3; }));
        CHECK(capture.status() == CaptureStatus::Running);
        stream.failRead(late, VideoCapture::lateFramesUntilLost);
        REQUIRE(eventually([&] { return capture.status() == CaptureStatus::Lost; }));
        CHECK(capture.stats().lateFrames == (2 * VideoCapture::lateFramesUntilLost) - 1);
    }
}

TEST_CASE("Stopping does not wait for the next frame", "[video][capture]")
{
    gc::test::FakeCameraStream stream;
    VideoCapture capture{stream};
    capture.start("cam", mode);
    REQUIRE(eventually([&] { return capture.status() == CaptureStatus::Running; }));
    const auto before = std::chrono::steady_clock::now();
    capture.stop();
    CHECK(std::chrono::steady_clock::now() - before < 500ms);

    VideoCapture::Frame frame;
    CHECK_FALSE(capture.takeNewest(frame, 10ms));
}

TEST_CASE("While recording every frame also goes to the take, with its arrival time", "[video][capture][recording]")
{
    gc::test::FakeCameraStream stream;
    VideoCapture capture{stream, thirtyFps()};
    capture.start("cam", mode);
    stream.frames(2, 100); // before Record: not in the take
    REQUIRE(eventually([&] { return capture.stats().frames == 2; }));

    gc::VideoTap tap{16};
    capture.startRecording(tap);
    stream.frames(3, 200);
    REQUIRE(eventually([&] { return capture.stats().frames == 5; }));
    capture.stopRecording();
    stream.frames(1, 300); // after Stop: not in the take
    REQUIRE(eventually([&] { return capture.stats().frames == 6; }));

    std::vector<gc::TimedPacket> taken;
    while (gc::TimedPacket* packet = tap.packets.front()) {
        taken.push_back(std::move(*packet));
        tap.packets.pop();
    }
    REQUIRE(taken.size() == 3);
    CHECK(taken[0].data.size() == 200);
    CHECK(taken[0].timeNs == 3 * 33'333'334);
    CHECK(taken[2].timeNs == 5 * 33'333'334);
    // The preview still gets the newest frame.
    VideoCapture::Frame frame;
    REQUIRE(capture.takeNewest(frame, 100ms));
    CHECK(frame.number == 6);
}

TEST_CASE("Frames the recorder had no room for are counted", "[video][capture][recording]")
{
    gc::test::FakeCameraStream stream;
    VideoCapture capture{stream, thirtyFps()};
    capture.start("cam", mode);
    gc::VideoTap tap{2};
    capture.startRecording(tap);
    stream.frames(5, 10);
    REQUIRE(eventually([&] { return capture.stats().frames == 5; }));
    capture.stopRecording();
    CHECK(tap.dropped > 0);
    CHECK(tap.packets.size() + tap.dropped == 5);
}
