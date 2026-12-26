// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>

namespace gc::adapters {

/// How much of the CPU a child process may take from the rest of the PC.
enum class ProcessPriority : std::uint8_t {
    Normal,
    Low, ///< runs when nothing else needs the CPU: work in the background that must not slow down a take
};

/// How a finished child process ended.
struct ProcessOutcome {
    int exitCode{0};
    /// The end of what it wrote to stderr (at most `ChildProcess::errorTailBytes`), for the log and error details.
    std::string errorTail;
};

/// Runs a program to completion on the calling thread. Its stdout is delivered line by line; its stderr is
/// kept apart, and only its end is kept. Arguments and paths are UTF-8 and reach the program unchanged, spaces and
/// non-ASCII characters included (no shell is involved).
class ChildProcess {
public:
    static constexpr std::size_t errorTailBytes = 4'096;

    /// Called for every complete stdout line, without its line ending.
    using LineHandler = std::function<void(std::string_view line)>;
    /// Asked several times a second; returning true stops the program.
    using CancelCheck = std::function<bool()>;

    /// `arguments[0]` is the program: a path, or a bare name the OS looks up in `PATH`. Fails with NotFound when the
    /// program does not exist, Cancelled when `cancelled` asked for the stop; a program that runs and fails is an
    /// outcome with its exit code, not an error.
    [[nodiscard]] static Expected<ProcessOutcome> run(std::span<const std::string> arguments,
        const LineHandler& onOutputLine, const CancelCheck& cancelled,
        ProcessPriority priority = ProcessPriority::Normal);
};

/// The `ffmpeg` to run: the one shipped next to the app when it exists, otherwise the bare name for the `PATH` (the
/// development shell).
[[nodiscard]] std::string locateFfmpeg(const std::filesystem::path& appFolder);

} // namespace gc::adapters
