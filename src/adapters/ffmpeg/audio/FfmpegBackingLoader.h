// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/ports/BackingLoader.h"

#include <chrono>

namespace gc::adapters {

/// `BackingLoader` over libavformat, libavcodec and libswresample. Stateless: any thread.
class FfmpegBackingLoader final : public audio::BackingLoader {
public:
    /// Longer songs are refused: 30 minutes are already 691 MB at 48 kHz.
    static constexpr std::chrono::seconds defaultMaxLength = std::chrono::minutes{30};

    explicit FfmpegBackingLoader(std::chrono::seconds maxLength = defaultMaxLength) noexcept
        : maxLength_(maxLength)
    {}

    [[nodiscard]] Expected<audio::BackingAudio> load(
        const std::filesystem::path& file, double sampleRate, const std::stop_token& stop) const override;

private:
    std::chrono::seconds maxLength_;
};

} // namespace gc::adapters
