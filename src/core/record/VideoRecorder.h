// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/base/RecordingTap.h"
#include "core/base/VideoTap.h"
#include "core/record/ClockTrack.h"
#include "core/record/ports/VideoSink.h"

#include <atomic>
#include <cstdint>
#include <limits>
#include <mutex>
#include <optional>
#include <thread>

namespace gc::record {

/// What the video recorder did with the frames it received.
struct VideoRecorderStats {
    std::uint64_t written{0};
    std::uint64_t beforeStart{0}; ///< from before the take's first sample (or not decodable on their own), left out
    /// Take position of the first frame written, in samples; none before it. Negative when the frames the take starts
    /// with need earlier ones (`VideoCoding::H264`): finalize cuts those.
    std::optional<std::int64_t> firstPosition;
};

/// The take's video recorder thread: takes the camera frames from the video tap, places each on the
/// take timeline from its time and the audio clock points (`ClockTrack`), and writes it to the sink, already
/// opened by the caller. It owns the audio tap's clock queue. Main thread: construct, `finish`, `stats`, `error`.
class VideoRecorder {
public:
    VideoRecorder(RecordingTap& audio, VideoTap& video, VideoSink& sink, double sampleRate, VideoCoding coding);
    VideoRecorder(const VideoRecorder&) = delete;
    VideoRecorder& operator=(const VideoRecorder&) = delete;
    VideoRecorder(VideoRecorder&&) = delete;
    VideoRecorder& operator=(VideoRecorder&&) = delete;
    /// Same as `finish`.
    ~VideoRecorder();

    /// Call once the capture and the engine have let go of the taps: writes what is left, closes the sink and ends the
    /// thread.
    void finish();

    [[nodiscard]] VideoRecorderStats stats() const noexcept;
    /// The first sink error (disk full…); the take must stop. Writing stops at that point.
    [[nodiscard]] std::optional<Error> error() const;
    [[nodiscard]] bool failed() const noexcept { return failed_.load(std::memory_order_acquire); }

private:
    static constexpr std::int64_t noPosition = std::numeric_limits<std::int64_t>::min();

    void run(const std::stop_token& stop);
    /// Handles what is ready now; false when nothing was.
    bool step();
    void fail(Error error);

    RecordingTap& audio_;
    VideoTap& video_;
    VideoSink& sink_;
    double sampleRate_;
    bool keepsLeadIn_;
    std::optional<ClockTrack> track_;       // recorder thread only, from the take's first sample on
    std::int64_t lastPosition_{noPosition}; // recorder thread only
    std::atomic<std::uint64_t> written_{0};
    std::atomic<std::uint64_t> beforeStart_{0};
    std::atomic<std::int64_t> firstPosition_{noPosition};
    std::atomic<bool> failed_{false};
    std::atomic<bool> finished_{false};
    mutable std::mutex errorMutex_;
    std::optional<Error> error_;
    std::jthread thread_;
};

} // namespace gc::record
