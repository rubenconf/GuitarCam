// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>

namespace gc::record {

/// How the camera's frames are coded (the recordable camera formats).
enum class VideoCoding : std::uint8_t {
    Mjpeg,   ///< each frame is a JPEG image
    Yuyv422, ///< raw packed 4:2:2
    Nv12,    ///< raw 4:2:0, a Y plane then interleaved UV
    H264,    ///< compressed, Annex B, without B-frames: a frame may need the ones before it, back to a key frame
};

struct VideoFormat {
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::uint32_t fpsNumerator{0}; ///< the camera's nominal rate; the frames themselves arrive when they arrive
    std::uint32_t fpsDenominator{1};
    VideoCoding coding{VideoCoding::Mjpeg};
};

/// Driven port: the take's intermediate video file (`take_video.mkv`). Each frame keeps the instant it was
/// captured, as a position on the take timeline. Used by one thread.
class VideoSink {
public:
    VideoSink() = default;
    VideoSink(const VideoSink&) = delete;
    VideoSink& operator=(const VideoSink&) = delete;
    VideoSink(VideoSink&&) = delete;
    VideoSink& operator=(VideoSink&&) = delete;
    virtual ~VideoSink() = default;

    /// Creates (or replaces) `file` for frames of `format`; positions are counted in samples at `sampleRate`.
    virtual Expected<void> open(const std::filesystem::path& file, const VideoFormat& format, double sampleRate) = 0;
    /// Adds one frame shown from `positionSamples` on (increasing from frame to frame; negative before the take's first
    /// sample). `key`: it can be shown without the frames before it; the first one must.
    virtual Expected<void> write(std::span<const std::byte> frame, std::int64_t positionSamples, bool key) = 0;
    /// Completes the file. Also done by the destructor, without reporting errors.
    virtual Expected<void> close() = 0;
};

} // namespace gc::record
