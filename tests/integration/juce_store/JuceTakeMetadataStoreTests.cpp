// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// take.json round trip, older files, and damaged files.

#include "adapters/juce/store/JuceTakeMetadataStore.h"

#include "core/record/TakeFolder.h"
#include "support/TemporaryDirectory.h"

#include <catch2/catch_test_macros.hpp>

#include <fstream>

using gc::record::TakeMetadata;

namespace {

TakeMetadata fullTake()
{
    TakeMetadata take;
    take.appVersion = "0.4.0";
    take.startedAt = "2026-12-07T09:05:03";
    take.state = gc::record::TakeState::Recorded;
    take.audioDevice = "Interface \xc3\xb1"; // u+00F1
    take.sampleRate = 44'100.0;
    take.bufferFrames = 128;
    take.input = "Input 1";
    take.dryChannels = 2;
    take.latencies = {.output = 240, .input = 192, .chain = 64};
    take.offsets = {.instrumentMs = -1.5, .cameraMs = 80.0};
    take.plugins = {"Amp", "Reverb"};
    take.backing =
        gc::record::TakeBacking{.file = "canci\xc3\xb3n.mp3", .startSeconds = 12.25, .plugins = {"EQ"}}; // u+00F3
    take.camera = gc::record::TakeCamera{.name = "Webcam",
        .format = {.width = 1'280,
            .height = 720,
            .fpsNumerator = 30'000,
            .fpsDenominator = 1'001,
            .coding = gc::record::VideoCoding::Yuyv422},
        .firstPosition = 4'800,
        .framesWritten = 900,
        .framesBeforeStart = 1,
        .framesDropped = 2};
    take.audioFrames = 13'230'000'000; // past 32 bits
    take.audioFramesDropped = 3;
    take.duplicatedFrames = 68;
    take.droppedFramesCfr = 4;
    take.problem = "Disk full";
    return take;
}

} // namespace

TEST_CASE("take.json keeps every field", "[juce_store][take]")
{
    const gc::test::TemporaryDirectory temporary;
    gc::adapters::JuceTakeMetadataStore store;
    const auto take = fullTake();
    REQUIRE(store.save(temporary.path(), take).has_value());
    const auto loaded = store.load(temporary.path());
    REQUIRE(loaded.has_value());
    CHECK(loaded->appVersion == take.appVersion);
    CHECK(loaded->startedAt == take.startedAt);
    CHECK(loaded->state == take.state);
    CHECK(loaded->audioDevice == take.audioDevice);
    CHECK(loaded->sampleRate == take.sampleRate);
    CHECK(loaded->bufferFrames == take.bufferFrames);
    CHECK(loaded->input == take.input);
    CHECK(loaded->dryChannels == take.dryChannels);
    CHECK(loaded->latencies.output == 240);
    CHECK(loaded->latencies.input == 192);
    CHECK(loaded->latencies.chain == 64);
    CHECK(loaded->offsets.instrumentMs == -1.5);
    CHECK(loaded->offsets.cameraMs == 80.0);
    CHECK(loaded->plugins == take.plugins);
    CHECK(loaded->backing == take.backing);
    REQUIRE(loaded->camera.has_value());
    CHECK(loaded->camera->name == "Webcam");
    CHECK(loaded->camera->format.width == 1'280);
    CHECK(loaded->camera->format.fpsNumerator == 30'000);
    CHECK(loaded->camera->format.fpsDenominator == 1'001);
    CHECK(loaded->camera->format.coding == gc::record::VideoCoding::Yuyv422);
    CHECK(loaded->camera->firstPosition == 4'800);
    CHECK(loaded->camera->framesWritten == 900);
    CHECK(loaded->camera->framesBeforeStart == 1);
    CHECK(loaded->camera->framesDropped == 2);
    CHECK(loaded->audioFrames == 13'230'000'000);
    CHECK(loaded->audioFramesDropped == 3);
    CHECK(loaded->duplicatedFrames == 68);
    CHECK(loaded->droppedFramesCfr == 4);
    CHECK(loaded->problem == "Disk full");
}

TEST_CASE("A take without a camera, or whose first frame is not known yet, says so", "[juce_store][take]")
{
    const gc::test::TemporaryDirectory temporary;
    gc::adapters::JuceTakeMetadataStore store;
    auto take = fullTake();
    take.camera->firstPosition.reset();
    REQUIRE(store.save(temporary.path(), take).has_value());
    CHECK_FALSE(store.load(temporary.path())->camera->firstPosition.has_value());

    take.backing.reset();
    take.camera.reset();
    REQUIRE(store.save(temporary.path(), take).has_value());
    CHECK_FALSE(store.load(temporary.path())->camera.has_value());
    CHECK_FALSE(store.load(temporary.path())->backing.has_value());
}

TEST_CASE("A take.json with fields missing still loads with defaults", "[juce_store][take]")
{
    const gc::test::TemporaryDirectory temporary;
    std::ofstream{temporary.path() / gc::record::take_files::metadata} << R"({"audio": {"sampleRate": 48000}})";
    gc::adapters::JuceTakeMetadataStore store;
    const auto loaded = store.load(temporary.path());
    REQUIRE(loaded.has_value());
    CHECK(loaded->sampleRate == 48'000.0);
    CHECK(loaded->dryChannels == 1);
    CHECK(loaded->state == gc::record::TakeState::Recording);
}

TEST_CASE("A missing or damaged take.json is reported", "[juce_store][take]")
{
    const gc::test::TemporaryDirectory temporary;
    gc::adapters::JuceTakeMetadataStore store;
    CHECK(store.load(temporary.path()).error().code == gc::ErrorCode::NotFound);
    std::ofstream{temporary.path() / gc::record::take_files::metadata} << "{ not json";
    CHECK(store.load(temporary.path()).error().code == gc::ErrorCode::DataLoss);
    std::ofstream{temporary.path() / gc::record::take_files::metadata} << R"({"audio": {}})";
    CHECK(store.load(temporary.path()).error().code == gc::ErrorCode::DataLoss);
}
