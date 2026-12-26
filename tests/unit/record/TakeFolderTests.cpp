// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/TakeFolder.h"

#include "support/TemporaryDirectory.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <fstream>

using namespace std::chrono;
namespace record = gc::record;

TEST_CASE("A take folder is named after its local start time", "[record][take]")
{
    const auto start = local_days{year{2026} / December / 7} + hours{9} + minutes{5} + seconds{3};
    CHECK(record::takeFolderName(start) == "2026-12-07_09-05-03");
}

TEST_CASE("Take folders never overwrite each other", "[record][take]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto base = temporary.path() / "GuitarCam"; // created on the first take
    const auto first = record::createTakeFolder(base, "2026-12-07_09-05-03");
    const auto second = record::createTakeFolder(base, "2026-12-07_09-05-03");
    const auto third = record::createTakeFolder(base, "2026-12-07_09-05-03");
    REQUIRE(first.has_value());
    REQUIRE(second.has_value());
    REQUIRE(third.has_value());
    CHECK(first->filename() == "2026-12-07_09-05-03");
    CHECK(second->filename() == "2026-12-07_09-05-03_2");
    CHECK(third->filename() == "2026-12-07_09-05-03_3");
    CHECK(std::filesystem::is_directory(*third));
}

TEST_CASE("A take folder that cannot be created is an error", "[record][take]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto blocker = temporary.path() / "file";
    std::ofstream{blocker} << "x";
    CHECK_FALSE(record::createTakeFolder(blocker, "take").has_value());
}

TEST_CASE("The space a take needs counts both stems and the video", "[record][take]")
{
    // 48 kHz, 24-bit: mono dry 144'000 B/s + stereo processed 288'000 B/s.
    CHECK(record::takeBytesPerSecond(48'000.0, 3, std::nullopt) == 432'000.0);
    // + 1280×720 at 30 fps, 0.5 B/pixel: 13'824'000 B/s.
    const record::VideoFormat hd{.width = 1'280, .height = 720, .fpsNumerator = 30, .fpsDenominator = 1};
    CHECK(record::takeBytesPerSecond(48'000.0, 4, hd) == 576'000.0 + 13'824'000.0);
    // Ten minutes of a phone in 4K at 60 fps do not ask for a whole disk.
    const record::VideoFormat phone{
        .width = 3840, .height = 2160, .fpsNumerator = 60, .fpsDenominator = 1, .coding = record::VideoCoding::H264};
    CHECK(record::takeBytesPerSecond(48'000.0, 4, phone) * 600.0 < 15e9);
}

TEST_CASE("Free space: 10 minutes to start, 1 minute to go on", "[record][take]")
{
    constexpr double rate = 1'000.0; // bytes per second
    CHECK(record::judgeSpace(600'000, rate) == record::SpaceVerdict::Enough);
    CHECK(record::judgeSpace(599'999, rate) == record::SpaceVerdict::TooLittleToStart);
    CHECK(record::judgeSpace(60'000, rate) == record::SpaceVerdict::TooLittleToStart);
    CHECK(record::judgeSpace(59'999, rate) == record::SpaceVerdict::StopNow);
}

TEST_CASE("After finalize only the intermediate video is removed", "[record][take]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto& folder = temporary.path();
    for (const char* name : {record::take_files::video, record::take_files::output, record::take_files::dryStem,
             record::take_files::processedStem, record::take_files::metadata}) {
        std::ofstream{folder / name} << "x";
    }
    REQUIRE(record::removeIntermediates(folder).has_value());
    CHECK_FALSE(std::filesystem::exists(folder / record::take_files::video));
    for (const char* name : {record::take_files::output, record::take_files::dryStem, record::take_files::processedStem,
             record::take_files::metadata}) {
        CHECK(std::filesystem::exists(folder / name));
    }
    CHECK(record::removeIntermediates(folder).has_value()); // nothing left to remove is fine
}
