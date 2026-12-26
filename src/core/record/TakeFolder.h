// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/record/ports/VideoSink.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace gc::record {

/// The files of a take folder.
namespace take_files {
inline constexpr const char* dryStem = "instrument_dry.wav";
inline constexpr const char* processedStem = "instrument.wav";
inline constexpr const char* backingStem = "backing.wav"; ///< only in a take over a song
inline constexpr const char* video = "take_video.mkv";
inline constexpr const char* output = "take.mp4";
inline constexpr const char* metadata = "take.json";
} // namespace take_files

/// `YYYY-MM-DD_HH-MM-SS` of the local time the take starts.
[[nodiscard]] std::string takeFolderName(std::chrono::local_seconds start);

/// Creates `<base>/<name>` (and `base` when missing). If that folder exists, `<name>_2`, `<name>_3`… are tried.
[[nodiscard]] Expected<std::filesystem::path> createTakeFolder(
    const std::filesystem::path& base, const std::string& name);

/// Bytes a take writes per second: its 24-bit stems (`stemChannels` in all) and the intermediate video (an MJPEG
/// estimate on the safe side).
[[nodiscard]] double takeBytesPerSecond(double sampleRate, int stemChannels, const std::optional<VideoFormat>& video);

/// The free-space policy: a take needs room for 10 minutes to start, and stops below 1 minute.
enum class SpaceVerdict : std::uint8_t { Enough, TooLittleToStart, StopNow };
inline constexpr std::chrono::minutes minimumToStart{10};
inline constexpr std::chrono::minutes minimumToContinue{1};
[[nodiscard]] SpaceVerdict judgeSpace(std::uintmax_t availableBytes, double bytesPerSecond);

/// After a successful finalize only the intermediate video goes: the MP4, the stems and `take.json` stay.
Expected<void> removeIntermediates(const std::filesystem::path& folder);

} // namespace gc::record
