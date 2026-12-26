// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/ffmpeg/cli/FfmpegMediaFinalizer.h"

#include "adapters/ffmpeg/cli/FfmpegProgress.h"
#include "adapters/ffmpeg/cli/FinalizeCommand.h"
#include "adapters/os/ChildProcess.h"

#include <string_view>
#include <utility>

namespace gc::adapters {

namespace {

/// The last `count` lines of `text`, without the final line break.
std::string lastLines(std::string_view text, std::size_t count)
{
    while (text.ends_with('\n') || text.ends_with('\r')) {
        text.remove_suffix(1);
    }
    std::size_t start = text.size();
    for (std::size_t lines = 0; lines < count; ++lines) {
        const auto newline = start == 0 ? std::string_view::npos : text.rfind('\n', start - 1);
        if (newline == std::string_view::npos) {
            return std::string{text};
        }
        start = newline;
    }
    return std::string{text.substr(start + 1)};
}

} // namespace

FfmpegMediaFinalizer::FfmpegMediaFinalizer(std::string ffmpeg)
    : ffmpeg_(std::move(ffmpeg))
{}

Expected<record::FinalizeOutcome> FfmpegMediaFinalizer::finalize(
    const record::FinalizePlan& plan, const Progress& onProgress, const CancelCheck& cancelled)
{
    FfmpegProgress progress;
    const auto run = ChildProcess::run(
        finalizeCommand(plan, ffmpeg_),
        [&](std::string_view line) {
            if (progress.read(line) && onProgress) {
                onProgress(progress.seconds());
            }
        },
        cancelled, ProcessPriority::Low); // made in the background, maybe while the next take records
    if (!run) {
        auto error = run.error();
        if (error.code == ErrorCode::NotFound) {
            error.message = "ffmpeg was not found";
        }
        return std::unexpected(std::move(error));
    }
    if (run->exitCode != 0) {
        return std::unexpected(Error{.code = ErrorCode::Internal,
            .message = "ffmpeg could not make the video (exit code " + std::to_string(run->exitCode) + ")",
            .context = lastLines(run->errorTail, errorLines)});
    }
    return record::FinalizeOutcome{
        .duplicatedFrames = progress.duplicatedFrames(), .droppedFrames = progress.droppedFrames()};
}

} // namespace gc::adapters
