// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/StemWriter.h"

#include "support/FakeAudioFileWriter.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

using gc::record::StemWriter;
using gc::test::FakeAudioFile;
using gc::test::FakeAudioFileWriter;
using namespace std::chrono_literals;

namespace {

struct Stems {
    gc::RecordingTap tap{48'000.0, 0.5, 16};
    std::shared_ptr<FakeAudioFile> dry = std::make_shared<FakeAudioFile>();
    std::shared_ptr<FakeAudioFile> processed = std::make_shared<FakeAudioFile>();

    std::unique_ptr<StemWriter> writer(
        int dryChannels, std::chrono::milliseconds flush = StemWriter::defaultFlushInterval)
    {
        std::vector<gc::record::Stem> stems;
        stems.push_back(
            {.queue = tap.dry, .file = std::make_unique<FakeAudioFileWriter>(dry), .channels = dryChannels});
        stems.push_back({.queue = tap.processed, .file = std::make_unique<FakeAudioFileWriter>(processed)});
        return std::make_unique<StemWriter>(std::move(stems), flush);
    }
};

/// Pushes `frames` frames like the audio thread does, in blocks of 128: dry frame i = (i, -i), processed = (i/2, -i/2).
void produce(gc::RecordingTap& tap, int frames)
{
    for (int i = 0; i < frames;) {
        for (int end = std::min(frames, i + 128); i < end; ++i) {
            const auto value = static_cast<float>(i);
            while (!tap.dry.try_push({.left = value, .right = -value})) {
                std::this_thread::yield(); // only in the test: the real audio thread drops and counts
            }
            while (!tap.processed.try_push({.left = value / 2, .right = -value / 2})) {
                std::this_thread::yield();
            }
        }
    }
}

} // namespace

TEST_CASE("Every frame the audio thread pushed is written, in order", "[record][stems]")
{
    Stems stems;
    auto writer = stems.writer(1);
    constexpr int frames = 200'000; // more than the queue holds: the writer drains while the producer runs
    std::thread audio{[&] { produce(stems.tap, frames); }};
    audio.join();
    writer->finish();

    REQUIRE(stems.dry->frames() == frames);
    REQUIRE(stems.processed->frames() == frames);
    CHECK(stems.dry->right.empty()); // a mono input writes one channel
    CHECK(stems.processed->right.size() == frames);
    bool inOrder = true;
    for (int i = 0; i < frames; ++i) {
        const auto index = static_cast<std::size_t>(i);
        inOrder = inOrder && stems.dry->left[index] == static_cast<float>(i) &&
            stems.processed->left[index] == static_cast<float>(i) / 2 &&
            stems.processed->right[index] == -static_cast<float>(i) / 2;
    }
    CHECK(inOrder);
    CHECK(writer->framesWritten() == frames);
    CHECK(stems.dry->completed);
    CHECK(stems.processed->completed);
}

TEST_CASE("A stereo input writes both channels of the dry stem", "[record][stems]")
{
    Stems stems;
    auto writer = stems.writer(2);
    produce(stems.tap, 1'000);
    writer->finish();
    REQUIRE(stems.dry->right.size() == 1'000);
    CHECK(stems.dry->right[10] == -10.0F);
}

TEST_CASE("Headers are refreshed while recording", "[record][stems]")
{
    Stems stems;
    auto writer = stems.writer(1, 20ms);
    std::this_thread::sleep_for(150ms);
    writer->finish();
    CHECK(stems.dry->flushes >= 3);
    CHECK(stems.processed->flushes >= 3);
}

TEST_CASE("A full disk stops writing, keeps the error and keeps the queues empty", "[record][stems]")
{
    Stems stems;
    stems.processed->failAfterFrames = 5'000;
    auto writer = stems.writer(1);
    produce(stems.tap, 60'000); // only finishes if the writer keeps draining after the failure

    const auto deadline = std::chrono::steady_clock::now() + 2s;
    while (!writer->failed() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
    }
    writer->finish();
    REQUIRE(writer->failed());
    CHECK(writer->error().value_or(gc::Error{}).code == gc::ErrorCode::ResourceExhausted);
    CHECK(stems.processed->frames() <= 5'000);
    CHECK(stems.dry->frames() < 60'000); // writing stopped for both files
    CHECK(stems.tap.processed.empty());
}
