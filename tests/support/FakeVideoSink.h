// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/ports/VideoSink.h"

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <vector>

namespace gc::test {

/// Keeps what a video sink was given.
class FakeVideoSink final : public record::VideoSink {
public:
    struct Written {
        std::byte fill{};
        std::int64_t position{0};
        bool key{false};
    };

    Expected<void> open(
        const std::filesystem::path& file, const record::VideoFormat& format, double sampleRate) override
    {
        const std::scoped_lock lock{mutex_};
        path_ = file;
        format_ = format;
        sampleRate_ = sampleRate;
        return {};
    }

    Expected<void> write(std::span<const std::byte> frame, std::int64_t positionSamples, bool key) override
    {
        const std::scoped_lock lock{mutex_};
        if (failAfter_ && frames_.size() >= *failAfter_) {
            return std::unexpected(Error{.code = ErrorCode::ResourceExhausted, .message = "disk full", .context = {}});
        }
        frames_.push_back(
            {.fill = frame.empty() ? std::byte{} : frame.front(), .position = positionSamples, .key = key});
        return {};
    }

    Expected<void> close() override
    {
        const std::scoped_lock lock{mutex_};
        ++closes_;
        return {};
    }

    void failAfter(std::size_t frames)
    {
        const std::scoped_lock lock{mutex_};
        failAfter_ = frames;
    }
    [[nodiscard]] std::vector<Written> frames() const
    {
        const std::scoped_lock lock{mutex_};
        return frames_;
    }
    [[nodiscard]] int closes() const
    {
        const std::scoped_lock lock{mutex_};
        return closes_;
    }

private:
    mutable std::mutex mutex_;
    std::filesystem::path path_;
    record::VideoFormat format_;
    double sampleRate_{0.0};
    std::vector<Written> frames_;
    std::optional<std::size_t> failAfter_;
    int closes_{0};
};

} // namespace gc::test
