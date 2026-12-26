// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/ports/MediaFinalizer.h"

#include <cstddef>
#include <string>

namespace gc::adapters {

/// `MediaFinalizer` through the `ffmpeg` program: runs `finalizeCommand`, reports `-progress`, and
/// on failure gives the end of ffmpeg's error output as the error's context.
class FfmpegMediaFinalizer final : public record::MediaFinalizer {
public:
    /// `ffmpeg` as `locateFfmpeg` found it.
    explicit FfmpegMediaFinalizer(std::string ffmpeg);

    Expected<record::FinalizeOutcome> finalize(
        const record::FinalizePlan& plan, const Progress& onProgress, const CancelCheck& cancelled) override;

    /// Lines of ffmpeg's error output kept in a failure.
    static constexpr std::size_t errorLines = 20;

private:
    std::string ffmpeg_;
};

} // namespace gc::adapters
