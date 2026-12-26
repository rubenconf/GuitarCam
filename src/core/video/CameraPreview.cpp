// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/video/CameraPreview.h"

#include <chrono>

namespace gc::video {

namespace {

/// How long a wait lasts before the thread checks whether it should stop.
constexpr std::chrono::milliseconds pollInterval{100};

} // namespace

CameraPreview::CameraPreview(VideoCapture& capture, PreviewDecoder& decoder, FrameBuffer& buffer) noexcept
    : capture_(capture)
    , decoder_(decoder)
    , buffer_(buffer)
{}

CameraPreview::~CameraPreview()
{
    stop();
}

Expected<void> CameraPreview::start(const CameraMode& mode)
{
    stop();
    if (auto configured = decoder_.configure(mode); !configured) {
        return configured;
    }
    damaged_.store(0, std::memory_order_relaxed);
    buffer_.reopen();
    thread_ = std::jthread{[this](const std::stop_token& token) { run(token); }};
    return {};
}

void CameraPreview::stop()
{
    if (thread_.joinable()) {
        thread_.request_stop();
        buffer_.close();
        thread_.join();
    }
}

void CameraPreview::run(const std::stop_token& stop)
{
    VideoCapture::Frame packet;
    PreviewFrame frame;
    while (!stop.stop_requested()) {
        if (!buffer_.waitUntilTaken(pollInterval) || !capture_.takeNewest(packet, pollInterval)) {
            continue;
        }
        const auto width = buffer_.viewWidth();
        const auto height = buffer_.viewHeight();
        const bool sized = width > 0 && height > 0;
        if (decoder_.decode(packet.packet, sized ? width : defaultWidth, sized ? height : defaultHeight, frame)) {
            frame.number = packet.number;
            buffer_.publish(frame);
        } else {
            damaged_.fetch_add(1, std::memory_order_relaxed);
        }
    }
}

} // namespace gc::video
