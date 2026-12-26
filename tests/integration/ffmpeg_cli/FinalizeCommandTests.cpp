// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Golden tests for the finalize command line: any change to it shows up here and must be deliberate.

#include "adapters/ffmpeg/cli/FinalizeCommand.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

using gc::record::FinalizePlan;

namespace {

std::string joined(const std::vector<std::string>& arguments)
{
    std::string line;
    for (const auto& argument : arguments) {
        line += (line.empty() ? "" : " ") + argument;
    }
    return line;
}

} // namespace

TEST_CASE("A take with a camera and a backing", "[ffmpeg][finalize]")
{
    const FinalizePlan plan{.sampleRate = 48'000.0,
        .video =
            gc::record::VideoInput{
                .file = "take_video.mkv", .delay = 240, .firstPosition = 48, .fpsNumerator = 30, .fpsDenominator = 1},
        .mix = {{.file = "instrument.wav", .shift = -304}, {.file = "backing.wav", .shift = 192}},
        .output = "take.mp4"};
    CHECK(joined(gc::adapters::finalizeCommand(plan, "ffmpeg")) ==
        "ffmpeg -hide_banner -nostdin -y -loglevel error -nostats -progress pipe:1"
        " -i take_video.mkv -i instrument.wav -i backing.wav"
        " -filter_complex [1:a]atrim=start_sample=304,asetpts=PTS-STARTPTS[a0];[2:a]adelay=delays=192S:all=1[a1];"
        "[a0][a1]amix=inputs=2:duration=shortest:normalize=0[aout];"
        "[0:v]scale=in_color_matrix=bt601:in_range=full:out_color_matrix=bt709:out_range=limited,format=yuv420p[vout]"
        " -map [vout] -fps_mode cfr -r 30/1 -c:v libx264 -preset veryfast -crf 18 -pix_fmt yuv420p"
        " -color_range tv -colorspace bt709 -color_primaries bt709 -color_trc bt709"
        " -map [aout] -c:a aac -b:a 320k -ar 48000 -shortest -movflags +faststart take.mp4");
}

TEST_CASE(
    "A phone's video keeps its colours, loses its lead-in and holds its last picture", "[ffmpeg][finalize][phone]")
{
    const FinalizePlan plan{.sampleRate = 48'000.0,
        .video = gc::record::VideoInput{.file = "take_video.mkv",
            .delay = 240,
            .firstPosition = -4'800,
            .fpsNumerator = 30,
            .fpsDenominator = 1,
            .coding = gc::record::VideoCoding::H264,
            .leadIn = 4'800},
        .mix = {{.file = "instrument.wav", .shift = 0}},
        .output = "take.mp4"};
    CHECK(joined(gc::adapters::finalizeCommand(plan, "ffmpeg"))
            .contains("[0:v]setpts=PTS-(4800/48000)/TB,fps=fps=30/1:start_time=0,tpad=stop=-1:stop_mode=clone,"
                      "scale=out_color_matrix=bt709:out_range=limited,format=yuv420p[vout]"));
}

TEST_CASE("A take without a camera, instrument only", "[ffmpeg][finalize]")
{
    const FinalizePlan plan{.sampleRate = 44'100.0,
        .video = std::nullopt,
        .mix = {{.file = "instrument.wav", .shift = 0}},
        .output = "take.mp4"};
    CHECK(joined(gc::adapters::finalizeCommand(plan, "ffmpeg.exe")) ==
        "ffmpeg.exe -hide_banner -nostdin -y -loglevel error -nostats -progress pipe:1"
        " -i instrument.wav -filter_complex [0:a]anull[a0];[a0]anull[aout]"
        " -map [aout] -c:a aac -b:a 320k -ar 48000 -shortest -movflags +faststart take.mp4");
}

TEST_CASE("Paths stay whole arguments, spaces and non-ASCII included", "[ffmpeg][finalize]")
{
    const auto folder = std::filesystem::path{u8"C:/Videos/toma \u00f1"};
    const FinalizePlan plan{.sampleRate = 48'000.0,
        .video = std::nullopt,
        .mix = {{.file = folder / "instrument.wav", .shift = 0}},
        .output = folder / "take.mp4"};
    auto arguments = gc::adapters::finalizeCommand(plan, "ffmpeg");
    for (auto& argument : arguments) {
        std::ranges::replace(argument, '\\', '/'); // Windows joins paths with its own separator
    }
    CHECK(arguments.back() == "C:/Videos/toma \xc3\xb1/take.mp4");
    CHECK(std::ranges::find(arguments, "C:/Videos/toma \xc3\xb1/instrument.wav") != arguments.end());
}
