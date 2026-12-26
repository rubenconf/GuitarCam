// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Songs made by the real ffmpeg, read back through the loader: length, pitch, sides, and what it refuses.

#include "adapters/ffmpeg/audio/FfmpegBackingLoader.h"

#include "adapters/os/ChildProcess.h"
#include "support/TemporaryDirectory.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

using Catch::Matchers::WithinAbs;
using gc::ErrorCode;
using gc::adapters::FfmpegBackingLoader;

namespace {

/// Makes `file` from an FFmpeg test source, e.g. "sine=f=1000:d=2:r=44100".
void makeSong(
    const std::filesystem::path& file, const std::string& source, const std::vector<std::string>& options = {})
{
    const auto name = file.u8string();
    std::vector<std::string> arguments{
        gc::adapters::locateFfmpeg({}), "-v", "error", "-y", "-f", "lavfi", "-i", source};
    std::ranges::copy(options, std::back_inserter(arguments));
    arguments.emplace_back(name.begin(), name.end());
    const auto made = gc::adapters::ChildProcess::run(arguments, [](std::string_view) {}, [] { return false; });
    REQUIRE(made.has_value());
    INFO(made->errorTail);
    REQUIRE(made->exitCode == 0);
}

/// Frequency from the upward zero crossings, leaving out both ends (codecs fade there).
double frequency(std::span<const float> signal, double sampleRate)
{
    const auto middle = signal.subspan(signal.size() / 4, signal.size() / 2);
    std::size_t crossings = 0;
    for (std::size_t i = 1; i < middle.size(); ++i) {
        crossings += (middle[i - 1] < 0.0F && middle[i] >= 0.0F) ? 1U : 0U;
    }
    return static_cast<double>(crossings) * sampleRate / static_cast<double>(middle.size());
}

float peak(std::span<const float> signal)
{
    float highest = 0.0F;
    for (const float sample : signal) {
        highest = std::max(highest, std::abs(sample));
    }
    return highest;
}

} // namespace

TEST_CASE("Every format plays at its own speed and pitch at the device rate", "[ffmpeg_audio]")
{
    const gc::test::TemporaryDirectory folder;
    const std::string name = GENERATE("song.wav", "song.aiff", "song.flac", "song.mp3", "song.ogg");
    const int fileRate = GENERATE(44'100, 48'000);
    const double deviceRate = GENERATE(44'100.0, 48'000.0, 96'000.0);
    CAPTURE(name, fileRate, deviceRate);
    const auto file = folder.path() / name;
    makeSong(file, "sine=f=1000:d=2:r=" + std::to_string(fileRate), {"-ac", "2"});

    const auto song = FfmpegBackingLoader{}.load(file, deviceRate, {});
    REQUIRE(song.has_value());
    CHECK(song->sampleRate == deviceRate);
    CHECK(song->right.size() == song->left.size());
    CHECK_THAT(static_cast<double>(song->left.size()) / deviceRate, WithinAbs(2.0, 0.03)); // MP3 and OGG pad a little
    CHECK_THAT(frequency(song->left, deviceRate), WithinAbs(1'000.0, 2.0));
    CHECK_THAT(frequency(song->right, deviceRate), WithinAbs(1'000.0, 2.0));
}

TEST_CASE("Resampling keeps the length exact and every moment in its place", "[ffmpeg_audio]")
{
    const gc::test::TemporaryDirectory folder;
    const auto file = folder.path() / "click.wav";
    // Silence with one full-scale sample at exactly half a second.
    makeSong(file, "aevalsrc=exprs='if(eq(n,22050),1,0)':s=44100:d=1", {"-c:a", "pcm_f32le"});

    const auto song = FfmpegBackingLoader{}.load(file, 48'000.0, {});
    REQUIRE(song.has_value());
    CHECK_THAT(static_cast<double>(song->left.size()), WithinAbs(48'000.0, 1.0));
    const auto loudest = std::ranges::max_element(song->left, {}, [](float sample) { return std::abs(sample); });
    CHECK_THAT(static_cast<double>(std::distance(song->left.begin(), loudest)), WithinAbs(24'000.0, 1.0));
}

TEST_CASE("A mono song has the same level on both sides; a stereo one keeps its sides", "[ffmpeg_audio]")
{
    const gc::test::TemporaryDirectory folder;
    const auto file = folder.path() / "song.wav";
    SECTION("mono")
    {
        makeSong(file, "aevalsrc=exprs='0.5*sin(2*PI*440*t)':s=48000:d=1", {"-c:a", "pcm_f32le"});
        const auto song = FfmpegBackingLoader{}.load(file, 0.0, {});
        REQUIRE(song.has_value());
        CHECK(song->sampleRate == 48'000.0); // 0 asks for the file's own rate
        CHECK_THAT(peak(song->left), WithinAbs(0.5, 0.001));
        CHECK(song->right == song->left);
    }
    SECTION("stereo")
    {
        makeSong(file, "aevalsrc=exprs='0.5*sin(2*PI*440*t)|0':s=48000:d=1", {"-c:a", "pcm_f32le"});
        const auto song = FfmpegBackingLoader{}.load(file, 48'000.0, {});
        REQUIRE(song.has_value());
        CHECK_THAT(peak(song->left), WithinAbs(0.5, 0.001));
        CHECK(peak(song->right) == 0.0F);
    }
}

TEST_CASE("Songs load from folders with spaces and any alphabet", "[ffmpeg_audio]")
{
    const gc::test::TemporaryDirectory folder;
    const auto inside = folder.path() / std::filesystem::path{u8"canción ñ 音"};
    std::filesystem::create_directories(inside);
    const auto file = inside / std::filesystem::path{u8"pista à 1.flac"};
    makeSong(file, "sine=f=440:d=0.5:r=48000");
    CHECK(FfmpegBackingLoader{}.load(file, 48'000.0, {}).has_value());
}

TEST_CASE("What is not a usable song is refused with its reason", "[ffmpeg_audio]")
{
    const gc::test::TemporaryDirectory folder;
    const auto file = folder.path() / "song.wav";
    std::stop_source stop;
    FfmpegBackingLoader loader{std::chrono::seconds{3}};
    auto expected = ErrorCode::InvalidArgument;

    SECTION("missing")
    {
        expected = ErrorCode::NotFound;
    }
    SECTION("empty file")
    {
        std::ofstream{file}.flush();
    }
    SECTION("not audio")
    {
        std::ofstream{file} << "Am  F  C  G\n";
    }
    SECTION("a playlist that points elsewhere")
    {
        makeSong(folder.path() / "other.wav", "sine=d=0.1");
        std::ofstream{file} << "ffconcat version 1.0\nfile other.wav\n";
    }
    SECTION("no sound inside")
    {
        makeSong(file, "anullsrc=d=0.1", {"-frames:a", "0"});
    }
    SECTION("too long")
    {
        makeSong(file, "sine=d=4:r=8000");
        expected = ErrorCode::OutOfRange;
    }
    SECTION("cancelled")
    {
        makeSong(file, "sine=d=1");
        stop.request_stop();
        expected = ErrorCode::Cancelled;
    }

    const auto song = loader.load(file, 48'000.0, stop.get_token());
    REQUIRE_FALSE(song.has_value());
    CHECK(song.error().code == expected);
    CHECK(song.error().context == "song.wav");
    CHECK_FALSE(song.error().message.empty());
}
