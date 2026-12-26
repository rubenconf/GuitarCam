// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>
#include <string_view>

namespace gc::adapters {

/// Reads ffmpeg's `-progress` output, one `key=value` line at a time.
class FfmpegProgress {
public:
    /// Takes one line; true when it moved the output time forward.
    bool read(std::string_view line);

    [[nodiscard]] double seconds() const noexcept { return static_cast<double>(outTimeUs_) / 1e6; }
    [[nodiscard]] std::uint64_t duplicatedFrames() const noexcept { return duplicated_; }
    [[nodiscard]] std::uint64_t droppedFrames() const noexcept { return dropped_; }
    /// ffmpeg wrote `progress=end`.
    [[nodiscard]] bool ended() const noexcept { return ended_; }

private:
    std::int64_t outTimeUs_{0};
    std::uint64_t duplicated_{0};
    std::uint64_t dropped_{0};
    bool ended_{false};
};

} // namespace gc::adapters
