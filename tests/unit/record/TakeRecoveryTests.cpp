// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/TakeRecovery.h"

#include "core/record/TakeFolder.h"
#include "support/FakeTakeMetadataStore.h"
#include "support/TemporaryDirectory.h"

#include <catch2/catch_test_macros.hpp>

#include <fstream>

using gc::record::TakeState;
namespace record = gc::record;

namespace {

/// A take folder with the given files and, unless `state` is empty, a take.json in that state.
std::filesystem::path makeTake(const std::filesystem::path& base, const char* name, std::optional<TakeState> state,
    std::initializer_list<const char*> files, gc::test::FakeTakeMetadataStore& store)
{
    const auto folder = base / name;
    std::filesystem::create_directories(folder);
    for (const char* file : files) {
        std::ofstream{folder / file} << "x";
    }
    if (state) {
        record::TakeMetadata metadata;
        metadata.sampleRate = 48'000.0;
        metadata.state = *state;
        store.takes[folder] = metadata;
    }
    return folder;
}

} // namespace

TEST_CASE(
    "Unfinished takes are found, newest first; finished, failed and foreign folders are not", "[record][recovery]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto& base = temporary.path();
    gc::test::FakeTakeMetadataStore store;
    using namespace record::take_files;
    makeTake(base, "2026-12-07_09-00-00", TakeState::Recording, {processedStem, dryStem, video}, store);
    makeTake(base, "2026-12-07_10-00-00", TakeState::Recorded, {processedStem, dryStem}, store);
    makeTake(base, "2026-12-07_11-00-00", TakeState::Finalized, {processedStem, output}, store);
    makeTake(base, "2026-12-07_12-00-00", TakeState::Failed, {processedStem}, store);
    makeTake(base, "2026-12-07_13-00-00", TakeState::Recording, {}, store); // nothing was written
    makeTake(base, "holiday photos", std::nullopt, {processedStem}, store); // not a take

    const auto found = record::findUnfinishedTakes(base, store);
    REQUIRE(found.size() == 2);
    CHECK(found[0].folder.filename() == "2026-12-07_10-00-00");
    CHECK(found[1].folder.filename() == "2026-12-07_09-00-00");
    CHECK(found[1].metadata.state == TakeState::Recording);
}

TEST_CASE("No takes folder yet means no unfinished takes", "[record][recovery]")
{
    gc::test::FakeTakeMetadataStore store;
    CHECK(record::findUnfinishedTakes("/no/such/folder", store).empty());
}

TEST_CASE("A take's finalize request comes from its metadata", "[record][recovery]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto& folder = temporary.path();
    record::TakeMetadata metadata;
    metadata.sampleRate = 48'000.0;
    metadata.latencies = {.output = 240, .input = 192, .chain = 64};
    metadata.offsets = {.instrumentMs = 0.0, .cameraMs = 10.0};
    metadata.camera = record::TakeCamera{.name = "Webcam",
        .format = {.width = 640, .height = 480, .fpsNumerator = 30, .fpsDenominator = 1},
        .firstPosition = 4'800,
        .framesWritten = 10,
        .framesBeforeStart = 0,
        .framesDropped = 0};

    SECTION("with its video")
    {
        std::ofstream{folder / record::take_files::video} << "x";
        const auto request = record::finalizeRequest(folder, metadata);
        REQUIRE(request.mix.size() == 1);
        CHECK(request.mix[0].file == folder / record::take_files::processedStem);
        CHECK(request.mix[0].delay == 496);
        REQUIRE(request.video.has_value());
        CHECK(request.video->file == folder / record::take_files::video);
        CHECK(request.video->delay == 240 + 480);
        CHECK(request.video->firstPosition == 4'800);
        CHECK(request.video->fpsNumerator == 30);
        CHECK(request.output == folder / record::take_files::output);
    }
    SECTION("over a song")
    {
        metadata.backing = record::TakeBacking{.file = "song.mp3", .startSeconds = 3.0, .plugins = {}};
        const auto request = record::finalizeRequest(folder, metadata);
        REQUIRE(request.mix.size() == 2);
        CHECK(request.mix[0].delay == 496);
        CHECK(request.mix[1].file == folder / record::take_files::backingStem);
        CHECK(request.mix[1].delay == 0); // what the player heard is the reference
    }
    SECTION("the video file is gone")
    {
        CHECK_FALSE(record::finalizeRequest(folder, metadata).video.has_value());
    }
    SECTION("no frame was written")
    {
        std::ofstream{folder / record::take_files::video} << "x";
        metadata.camera->firstPosition.reset();
        CHECK_FALSE(record::finalizeRequest(folder, metadata).video.has_value());
    }
}
