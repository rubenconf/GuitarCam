// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/ports/VideoSink.h"

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

struct AVFormatContext;
struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct SwsContext;

namespace gc::adapters {

/// `VideoSink` as a Matroska file with one stream, muxed in-process by libavformat. MJPEG and H.264 camera
/// frames are stored as they came; raw frames (YUYV, NV12) are converted to full-range YUV 4:2:2 and compressed with
/// libavcodec's MJPEG encoder at quality 2. Each frame keeps its position (rounded to the file's millisecond clock).
class FfmpegVideoSink final : public record::VideoSink {
public:
    FfmpegVideoSink();
    FfmpegVideoSink(const FfmpegVideoSink&) = delete;
    FfmpegVideoSink& operator=(const FfmpegVideoSink&) = delete;
    FfmpegVideoSink(FfmpegVideoSink&&) = delete;
    FfmpegVideoSink& operator=(FfmpegVideoSink&&) = delete;
    ~FfmpegVideoSink() override;

    Expected<void> open(
        const std::filesystem::path& file, const record::VideoFormat& format, double sampleRate) override;
    Expected<void> write(std::span<const std::byte> frame, std::int64_t positionSamples, bool key) override;
    Expected<void> close() override;

private:
    /// The file header needs what an H.264 stream says about itself in its first key frame, so it waits for it.
    Expected<void> startH264(std::span<const std::byte> keyFrame);
    Expected<void> writeHeader();
    Expected<void> openEncoder(const record::VideoFormat& format, int sampleRate);
    Expected<void> encode(std::span<const std::byte> frame, std::int64_t positionSamples);
    /// Writes the encoder's finished packets (all of them when flushing).
    Expected<void> drainEncoder();
    Expected<void> writePacket();
    void release();

    AVFormatContext* output_{nullptr};
    AVCodecContext* encoder_{nullptr}; // raw modes only
    SwsContext* scaler_{nullptr};
    AVFrame* source_{nullptr};
    AVFrame* converted_{nullptr};
    AVPacket* packet_{nullptr};
    int rawFormat_{-1}; // AVPixelFormat of raw frames
    record::VideoFormat format_;
    int sampleRate_{0};
    std::int64_t lastDts_{-1}; // in the stream's time base
    bool started_{false};      // the header is written
    std::int64_t origin_{0};   // position of the file's time 0: negative when the first frame is before the take
    std::string file_;
};

} // namespace gc::adapters
