// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/ports/CameraStream.h"

#include <atomic>
#include <chrono>

struct AVFormatContext;
struct AVPacket;

namespace gc::adapters {

/// `CameraStream` over libavdevice: `v4l2` on Linux, `dshow` on Windows, opened with the mode's size, frame
/// rate and pixel format given explicitly. A device id `file:<path>` reads recorded frames instead (an MJPEG stream, or
/// raw frames of the mode's size and format): tests use it where there is no camera.
class FfmpegCameraStream final : public video::CameraStream {
public:
    FfmpegCameraStream();
    FfmpegCameraStream(const FfmpegCameraStream&) = delete;
    FfmpegCameraStream& operator=(const FfmpegCameraStream&) = delete;
    FfmpegCameraStream(FfmpegCameraStream&&) = delete;
    FfmpegCameraStream& operator=(FfmpegCameraStream&&) = delete;
    ~FfmpegCameraStream() override;

    Expected<void> open(const std::string& deviceId, const video::CameraMode& mode) override;
    Expected<void> read(video::CameraPacket& packet) override;
    void close() override;
    void interrupt() noexcept override;

private:
    static int interruptCallback(void* self) noexcept;

    AVFormatContext* context_{nullptr};
    AVPacket* packet_{nullptr};
    int streamIndex_{-1};
    std::atomic<bool> interrupted_{false};
    std::atomic<std::chrono::steady_clock::rep> deadline_{0}; // steady_clock ticks; 0 = none
    bool timedOut_{false};
};

} // namespace gc::adapters
