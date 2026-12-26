// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/SyncModel.h"
#include "core/record/ports/VideoSink.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gc::record {

/// The camera part of a take.
struct TakeCamera {
    std::string name;
    VideoFormat format;
    /// Take position of the first frame written, in samples (the video file starts there, `FinalizePlan`); unknown
    /// until a frame has been written.
    std::optional<std::int64_t> firstPosition;
    std::uint64_t framesWritten{0};
    std::uint64_t framesBeforeStart{0};
    std::uint64_t framesDropped{0}; ///< the recorder fell behind
};

/// The song a take was played over.
struct TakeBacking {
    std::string file;                 ///< its name, without the folder
    double startSeconds{0.0};         ///< where in the song the take starts
    std::vector<std::string> plugins; ///< its chain, in order

    bool operator==(const TakeBacking&) const = default;
};

enum class TakeState : std::uint8_t {
    Recording, ///< being recorded (or the app stopped while it was)
    Recorded,  ///< stems and video complete, not finalized yet
    Finalized, ///< `take.mp4` made
    Failed,    ///< finalize failed; everything is kept
};

/// Everything known about a take (`take.json`): what is needed to finalize it again later
/// (`TakeRecovery`), and what explains how it was made.
struct TakeMetadata {
    std::string appVersion;
    std::string startedAt; ///< local time, ISO 8601
    TakeState state{TakeState::Recording};
    std::string audioDevice;
    double sampleRate{0.0};
    std::uint32_t bufferFrames{0};
    std::string input; ///< the track's input, as shown to the user
    int dryChannels{1};
    Latencies latencies;
    SyncOffsets offsets;
    std::vector<std::string> plugins; ///< the instrument's chain, in order
    std::optional<TakeBacking> backing;
    std::optional<TakeCamera> camera;
    std::uint64_t audioFrames{0};        ///< frames in each stem
    std::uint64_t audioFramesDropped{0}; ///< frames the stem writer had no room for
    std::uint64_t duplicatedFrames{0};   ///< by finalize, to keep the constant frame rate
    std::uint64_t droppedFramesCfr{0};   ///< by finalize, to keep the constant frame rate
    std::string problem;                 ///< why the take stopped early or finalize failed
};

} // namespace gc::record
