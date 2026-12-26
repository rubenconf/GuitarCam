// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/SyncModel.h"
#include "core/record/ports/VideoSink.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace gc::record {

/// An audio stem that goes into the take's mix.
struct StemInput {
    std::filesystem::path file;
    std::int64_t delay{0}; ///< `D` of the stream, in samples
};

/// The take's intermediate video.
struct VideoInput {
    std::filesystem::path file;
    std::int64_t delay{0};         ///< `Dv`, in samples
    std::int64_t firstPosition{0}; ///< take position of its first frame, in samples (the file starts there)
    std::uint32_t fpsNumerator{30};
    std::uint32_t fpsDenominator{1};
    VideoCoding coding{VideoCoding::Mjpeg};
    /// Filled by `planFinalize`: samples to cut from the start of the file, recorded before the take only so that its
    /// first frames can be decoded.
    std::int64_t leadIn{0};
};

/// What finalize is asked to make.
struct FinalizeRequest {
    double sampleRate{48'000.0}; ///< of the stems
    std::optional<VideoInput> video;
    std::vector<StemInput> mix; ///< the instrument first, then the backing if there is one
    std::filesystem::path output;
};

/// One stem of the plan, moved so it lines up with the reference.
struct AlignedStem {
    std::filesystem::path file;
    /// Samples of silence put before the stem (positive) or samples cut from its start (negative).
    std::int64_t shift{0};
};

/// The pure plan the `MediaFinalizer` turns into one ffmpeg run: of the video only its lead-in is cut; each audio
/// stem is shifted to line up with it. Without a video the reference is the last stem of the mix (the backing when
/// there is one). The output lasts as long as the shortest aligned stream.
struct FinalizePlan {
    double sampleRate{48'000.0};
    std::optional<VideoInput> video;
    std::vector<AlignedStem> mix;
    std::filesystem::path output;
};

/// Fails (nullopt) when there is nothing to mix.
[[nodiscard]] std::optional<FinalizePlan> planFinalize(const FinalizeRequest& request);

} // namespace gc::record
