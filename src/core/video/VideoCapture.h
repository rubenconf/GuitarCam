// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/base/VideoTap.h"
#include "core/video/Camera.h"
#include "core/video/ports/CameraStream.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

namespace gc::video {

enum class CaptureStatus : std::uint8_t {
    Stopped,
    Opening,
    Running,
    OpenFailed, ///< the camera could not be opened; `VideoCapture::error()` says why
    Lost,       ///< the camera stopped sending (unplugged, or silent for several seconds); `error()` says how
};

/// What the capture measured, for the preview overlay and the log.
struct CaptureStats {
    std::uint64_t frames{0};
    double measuredFps{0.0};     ///< frames that arrived in the last second
    std::uint64_t lateFrames{0}; ///< waits of a whole second without a frame
};

/// The capture thread: opens the camera, reads every frame, stamps it on arrival and keeps the newest
/// one for the preview; while a take records, every frame also goes to its `VideoTap`. `start`, `stop`, `status`,
/// `error`, `stats` and the recording calls are for the main thread; `takeNewest` for the preview thread.
class VideoCapture {
public:
    /// Arrival clock in nanoseconds (steady); tests pass their own.
    using Clock = std::function<std::int64_t()>;

    /// A frame as it arrived.
    struct Frame {
        CameraPacket packet;
        std::int64_t arrivalNs{0};
        std::uint64_t number{0}; ///< 1 for the first frame after `start`
    };

    explicit VideoCapture(CameraStream& stream, Clock clock = steadyNanoseconds);
    VideoCapture(const VideoCapture&) = delete;
    VideoCapture& operator=(const VideoCapture&) = delete;
    VideoCapture(VideoCapture&&) = delete;
    VideoCapture& operator=(VideoCapture&&) = delete;
    ~VideoCapture();

    /// Stops any capture, then opens `deviceId` in `mode` on the capture thread and starts reading.
    void start(std::string deviceId, CameraMode mode);
    void stop();

    [[nodiscard]] CaptureStatus status() const noexcept { return status_.load(std::memory_order_acquire); }
    [[nodiscard]] std::optional<Error> error() const;
    [[nodiscard]] CaptureStats stats() const noexcept;

    /// Preview thread: waits up to `wait` for a frame that arrived since the last call and swaps it into `frame` (no
    /// copy; `frame`'s old buffer is reused for later frames). False on timeout or stop.
    bool takeNewest(Frame& frame, std::chrono::milliseconds wait);

    /// Frames that arrive from now on are also queued into `tap` (frames that do not fit are counted in it).
    void startRecording(VideoTap& tap);
    /// No frame goes to the tap once this returns, so it may then be drained and destroyed.
    void stopRecording();

    /// After this many 1-second waits in a row without a frame, the camera counts as stopped.
    static constexpr int lateFramesUntilLost = 5;

    static std::int64_t steadyNanoseconds();

private:
    void run(const std::string& deviceId, const CameraMode& mode, const std::stop_token& stop);
    void fail(Error error, CaptureStatus status);
    void deliver(CameraPacket& packet, std::int64_t arrival);

    CameraStream& stream_;
    Clock clock_;
    std::atomic<CaptureStatus> status_{CaptureStatus::Stopped};
    std::atomic<std::uint64_t> frames_{0};
    std::atomic<double> measuredFps_{0.0};
    std::atomic<std::uint64_t> lateFrames_{0};

    mutable std::mutex mutex_; // guards error_ and newest_
    std::condition_variable newFrame_;
    std::optional<Error> error_;
    Frame newest_;
    bool hasNewest_{false};
    bool stopping_{false};
    std::mutex recordingMutex_; // guards recording_ (held by the capture thread only while it queues a frame)
    VideoTap* recording_{nullptr};

    std::jthread thread_;
};

} // namespace gc::video
