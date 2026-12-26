// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/ffmpeg/cli/FfmpegProgress.h"

#include <charconv>

namespace gc::adapters {

namespace {

/// The number after `key=`; false when the line is another key or the value is not a number (ffmpeg writes "N/A"
/// before it knows).
template <typename T>
bool valueOf(std::string_view line, std::string_view key, T& value)
{
    if (!line.starts_with(key) || line.size() <= key.size() || line[key.size()] != '=') {
        return false;
    }
    const auto text = line.substr(key.size() + 1);
    T parsed{};
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), parsed); // NOLINT
    if (error != std::errc{} || end != text.data() + text.size()) {                            // NOLINT
        return false;
    }
    value = parsed;
    return true;
}

} // namespace

bool FfmpegProgress::read(std::string_view line)
{
    std::int64_t time = 0;
    if (valueOf(line, "out_time_us", time)) {
        if (time > outTimeUs_) {
            outTimeUs_ = time;
            return true;
        }
        return false;
    }
    if (valueOf(line, "dup_frames", duplicated_) || valueOf(line, "drop_frames", dropped_)) {
        return false;
    }
    if (line == "progress=end") {
        ended_ = true;
    }
    return false;
}

} // namespace gc::adapters
