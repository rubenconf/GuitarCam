// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/ports/BackingLoader.h"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <thread>

namespace gc::test {

/// `BackingLoader` without files: "missing" in the name is not found, anything else is a constant song.
class FakeBackingLoader final : public audio::BackingLoader {
public:
    static constexpr double ownRate = 44'100.0;

    [[nodiscard]] Expected<audio::BackingAudio> load(
        const std::filesystem::path& file, double sampleRate, const std::stop_token& stop) const override
    {
        ++loads;
        while (hold && !stop.stop_requested()) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        if (stop.stop_requested()) {
            ++cancelled;
            return std::unexpected(Error{.code = ErrorCode::Cancelled, .message = "Cancelled", .context = {}});
        }
        const auto name = file.filename().string();
        if (name.contains("missing")) {
            return std::unexpected(Error{.code = ErrorCode::NotFound, .message = "No such file", .context = name});
        }
        const double rate = sampleRate > 0.0 ? sampleRate : ownRate;
        const auto frames = static_cast<std::size_t>(seconds * rate);
        audio::BackingAudio song{.sampleRate = rate, .left = {}, .right = {}};
        song.left.assign(frames, level);
        song.right.assign(frames, level);
        return song;
    }

    double seconds{10.0};
    float level{0.25F};
    std::atomic<bool> hold{false}; ///< loads wait until this is false again (or they are cancelled)
    mutable std::atomic<int> loads{0};
    mutable std::atomic<int> cancelled{0};
};

} // namespace gc::test
