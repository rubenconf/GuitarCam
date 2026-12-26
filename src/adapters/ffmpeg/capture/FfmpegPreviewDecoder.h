// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/ports/PreviewDecoder.h"

struct AVCodecContext;
struct AVFrame;
struct AVPacket;
struct SwsContext;

namespace gc::adapters {

/// `PreviewDecoder` over libavcodec (MJPEG) and libswscale (any camera format → BGRA, scaled down).
class FfmpegPreviewDecoder final : public video::PreviewDecoder {
public:
    FfmpegPreviewDecoder();
    FfmpegPreviewDecoder(const FfmpegPreviewDecoder&) = delete;
    FfmpegPreviewDecoder& operator=(const FfmpegPreviewDecoder&) = delete;
    FfmpegPreviewDecoder(FfmpegPreviewDecoder&&) = delete;
    FfmpegPreviewDecoder& operator=(FfmpegPreviewDecoder&&) = delete;
    ~FfmpegPreviewDecoder() override;

    Expected<void> configure(const video::CameraMode& mode) override;
    Expected<void> decode(const video::CameraPacket& packet, std::uint32_t maxWidth, std::uint32_t maxHeight,
        video::PreviewFrame& frame) override;

private:
    void releaseDecoder();

    video::CameraMode mode_;
    int rawFormat_{-1};              // AVPixelFormat of raw modes; -1 for MJPEG
    AVCodecContext* codec_{nullptr}; // MJPEG only
    AVPacket* packet_{nullptr};
    AVFrame* source_{nullptr};
    AVFrame* target_{nullptr};
    SwsContext* scaler_{nullptr};
};

} // namespace gc::adapters
