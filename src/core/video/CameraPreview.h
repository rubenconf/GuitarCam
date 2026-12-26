// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/video/Camera.h"
#include "core/video/FrameBuffer.h"
#include "core/video/VideoCapture.h"
#include "core/video/ports/PreviewDecoder.h"

#include <atomic>
#include <cstdint>
#include <thread>

namespace gc::video {

/// The preview thread: decodes the capture's newest frame for the UI, at most one per frame the UI
/// has taken, so a hidden or slow window costs no decoding and never slows the capture. Main thread: `start`, `stop`,
/// `damaged`.
class CameraPreview {
public:
    /// Size decoded before the UI has said how large it draws the preview.
    static constexpr std::uint32_t defaultWidth = 1280;
    static constexpr std::uint32_t defaultHeight = 720;

    CameraPreview(VideoCapture& capture, PreviewDecoder& decoder, FrameBuffer& buffer) noexcept;
    CameraPreview(const CameraPreview&) = delete;
    CameraPreview& operator=(const CameraPreview&) = delete;
    CameraPreview(CameraPreview&&) = delete;
    CameraPreview& operator=(CameraPreview&&) = delete;
    ~CameraPreview();

    /// Starts decoding frames of `mode`; the decoder's answer when it cannot show this format.
    Expected<void> start(const CameraMode& mode);
    void stop();

    /// Frames that could not be decoded since `start`.
    [[nodiscard]] std::uint64_t damaged() const noexcept { return damaged_.load(std::memory_order_relaxed); }

private:
    void run(const std::stop_token& stop);

    VideoCapture& capture_;
    PreviewDecoder& decoder_;
    FrameBuffer& buffer_;
    std::atomic<std::uint64_t> damaged_{0};
    std::jthread thread_;
};

} // namespace gc::video
