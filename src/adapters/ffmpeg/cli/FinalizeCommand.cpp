// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/ffmpeg/cli/FinalizeCommand.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>

namespace gc::adapters {

namespace {

std::string utf8(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

/// Moves one stem so it lines up with the reference.
std::string alignment(std::int64_t shift)
{
    if (shift > 0) {
        return std::format("adelay=delays={}S:all=1", shift);
    }
    if (shift < 0) {
        return std::format("atrim=start_sample={},asetpts=PTS-STARTPTS", -shift);
    }
    return "anull";
}

/// Turns the camera's frames into what players expect: limited-range BT.709, tagged as such.
std::string videoFilter(const record::VideoInput& video, double sampleRate)
{
    if (video.coding != record::VideoCoding::H264) {
        // Webcam JPEG is full-range BT.601.
        return "[0:v]scale=in_color_matrix=bt601:in_range=full:out_color_matrix=bt709:out_range=limited,"
               "format=yuv420p[vout]";
    }
    // H.264 says its own colours. The take starts between two frames: what is shown at that moment is the first
    // picture. A phone that went away leaves its last picture, and the sound goes on.
    return std::format("[0:v]setpts=PTS-({}/{})/TB,fps=fps={}/{}:start_time=0,tpad=stop=-1:stop_mode=clone,"
                       "scale=out_color_matrix=bt709:out_range=limited,format=yuv420p[vout]",
        video.leadIn, std::llround(sampleRate), video.fpsNumerator, video.fpsDenominator);
}

} // namespace

std::vector<std::string> finalizeCommand(const record::FinalizePlan& plan, const std::string& ffmpeg)
{
    std::vector<std::string> arguments{
        ffmpeg, "-hide_banner", "-nostdin", "-y", "-loglevel", "error", "-nostats", "-progress", "pipe:1"};
    const std::size_t firstStem = plan.video ? 1 : 0;
    if (plan.video) {
        arguments.insert(arguments.end(), {"-i", utf8(plan.video->file)});
    }
    for (const auto& stem : plan.mix) {
        arguments.insert(arguments.end(), {"-i", utf8(stem.file)});
    }

    std::string graph;
    std::string mixInputs;
    for (std::size_t i = 0; i < plan.mix.size(); ++i) {
        graph += std::format("[{}:a]{}[a{}];", firstStem + i, alignment(plan.mix[i].shift), i);
        mixInputs += std::format("[a{}]", i);
    }
    if (plan.mix.size() == 1) {
        graph += "[a0]anull[aout]";
    } else {
        graph += std::format("{}amix=inputs={}:duration=shortest:normalize=0[aout]", mixInputs, plan.mix.size());
    }
    if (plan.video) {
        graph += ";" + videoFilter(*plan.video, plan.sampleRate);
    }
    arguments.insert(arguments.end(), {"-filter_complex", graph});

    if (plan.video) {
        arguments.insert(arguments.end(),
            {"-map", "[vout]", "-fps_mode", "cfr", "-r",
                std::format("{}/{}", plan.video->fpsNumerator, plan.video->fpsDenominator), "-c:v", "libx264",
                "-preset", "veryfast", "-crf", "18", "-pix_fmt", "yuv420p", "-color_range", "tv", "-colorspace",
                "bt709", "-color_primaries", "bt709", "-color_trc", "bt709"});
    }
    arguments.insert(arguments.end(),
        {"-map", "[aout]", "-c:a", "aac", "-b:a", "320k", "-ar", "48000", "-shortest", "-movflags", "+faststart",
            utf8(plan.output)});
    return arguments;
}

} // namespace gc::adapters
