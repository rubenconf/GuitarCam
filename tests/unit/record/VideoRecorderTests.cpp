// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/VideoRecorder.h"

#include "support/FakeVideoSink.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <thread>
#include <vector>

using gc::record::VideoCoding;
using gc::record::VideoRecorder;
using gc::test::FakeVideoSink;
using namespace std::chrono_literals;

namespace {

constexpr double rate = 48'000.0;
constexpr std::int64_t start = 96'000;          // S0: the device had run 2 s before Record
constexpr std::int64_t firstNs = 7'000'000'000; // host time of S0
constexpr std::int64_t blockNs = 10'000'000;    // 480 samples

struct Take {
    gc::RecordingTap audio{rate, 0.1, 1'024};
    gc::VideoTap video{64};
    FakeVideoSink sink;

    /// The audio thread: `blocks` blocks of 480 samples from S0 on.
    void runAudio(int blocks)
    {
        audio.startSample = start;
        for (std::int64_t block = 0; block < blocks; ++block) {
            REQUIRE(audio.clock.try_push(
                {.samplePosition = start + (block * 480), .hostTimeNs = firstNs + (block * blockNs)}));
        }
    }

    /// The capture thread: a frame filled with `fill` that arrived at `arrivalNs`.
    void frame(std::byte fill, std::int64_t arrivalNs, bool key = true)
    {
        REQUIRE(video.packets.try_push({.data = std::vector<std::byte>(16, fill), .timeNs = arrivalNs, .key = key}));
    }
};

} // namespace

TEST_CASE("Frames are placed on the take timeline where they arrived, jitter and gaps kept", "[record][video]")
{
    Take take;
    VideoRecorder recorder{take.audio, take.video, take.sink, rate, VideoCoding::Mjpeg};
    // Frames queue up before the first audio block: they wait for S0.
    take.frame(std::byte{1}, firstNs + 1'000'000);  // 1 ms in = 48 samples
    take.frame(std::byte{2}, firstNs + 35'000'000); // a frame 34 ms later
    std::this_thread::sleep_for(20ms);
    CHECK(take.sink.frames().empty());
    take.runAudio(100);
    take.frame(std::byte{3}, firstNs + 120'000'000);   // a gap: 17 fps in the dark
    take.frame(std::byte{4}, firstNs + 2'000'000'000); // after the last clock point: carried at the nominal rate
    recorder.finish();

    const auto frames = take.sink.frames();
    REQUIRE(frames.size() == 4);
    CHECK(frames[0].position == 48);
    CHECK(frames[1].position == 1'680);
    CHECK(frames[2].position == 5'760);
    CHECK(frames[3].position == 96'000);
    CHECK(frames[3].fill == std::byte{4});
    CHECK(recorder.stats().written == 4);
    CHECK(take.sink.closes() == 1);
}

TEST_CASE("Frames from before the take's first sample are left out and counted", "[record][video]")
{
    Take take;
    VideoRecorder recorder{take.audio, take.video, take.sink, rate, VideoCoding::Mjpeg};
    take.frame(std::byte{1}, firstNs - 20'000'000);
    take.frame(std::byte{2}, firstNs + 10'000'000);
    take.runAudio(10);
    recorder.finish();
    REQUIRE(take.sink.frames().size() == 1);
    CHECK(take.sink.frames()[0].fill == std::byte{2});
    CHECK(recorder.stats().beforeStart == 1);
}

TEST_CASE("Frames that land on the same sample still move forward", "[record][video]")
{
    Take take;
    VideoRecorder recorder{take.audio, take.video, take.sink, rate, VideoCoding::Mjpeg};
    take.runAudio(10);
    take.frame(std::byte{1}, firstNs + 10'000'000);
    take.frame(std::byte{2}, firstNs + 10'000'001);
    recorder.finish();
    REQUIRE(take.sink.frames().size() == 2);
    CHECK(take.sink.frames()[1].position == take.sink.frames()[0].position + 1);
}

TEST_CASE("A sink error stops writing, is kept, and the queue keeps draining", "[record][video]")
{
    Take take;
    take.sink.failAfter(2);
    VideoRecorder recorder{take.audio, take.video, take.sink, rate, VideoCoding::Mjpeg};
    take.runAudio(100);
    for (std::int64_t i = 0; i < 10; ++i) {
        take.frame(std::byte{1}, firstNs + (i * 33'000'000));
    }
    recorder.finish();
    CHECK(recorder.failed());
    CHECK(recorder.error().value_or(gc::Error{}).code == gc::ErrorCode::ResourceExhausted);
    CHECK(take.sink.frames().size() == 2);
    CHECK(take.video.packets.empty());
}

TEST_CASE("Frames that need earlier ones keep them, from a key frame on", "[record][video][phone]")
{
    Take take;
    VideoRecorder recorder{take.audio, take.video, take.sink, rate, VideoCoding::H264};
    take.frame(std::byte{1}, firstNs - 30'000'000, false); // its key frame is missing
    take.frame(std::byte{2}, firstNs - 20'000'000, true);
    take.frame(std::byte{3}, firstNs + 10'000'000, false);
    take.runAudio(10);
    recorder.finish();
    const auto frames = take.sink.frames();
    REQUIRE(frames.size() == 2);
    CHECK(frames[0].position == -960);
    CHECK(frames[0].key);
    CHECK(frames[1].position == 480);
    CHECK_FALSE(frames[1].key);
    CHECK(recorder.stats().firstPosition == -960);
    CHECK(recorder.stats().beforeStart == 1);
}

TEST_CASE("A frame that arrives a minute late is placed where it was captured", "[record][video][phone]")
{
    Take take;
    VideoRecorder recorder{take.audio, take.video, take.sink, rate, VideoCoding::H264};
    take.audio.startSample = start;
    // A sound card a little fast against the PC's clock: 480 samples every 9.99 ms.
    for (std::int64_t block = 0; block <= 6'000; ++block) {
        while (!take.audio.clock.try_push(
            {.samplePosition = start + (block * 480), .hostTimeNs = firstNs + (block * 9'990'000)})) {
            std::this_thread::yield();
        }
    }
    take.frame(std::byte{1}, firstNs + (100 * 9'990'000));
    recorder.finish();
    REQUIRE(take.sink.frames().size() == 1);
    CHECK(std::abs(take.sink.frames()[0].position - 48'000) <= 1);
}
