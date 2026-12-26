// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/PreviewFrame.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

namespace gc::video {

/// Hands the newest decoded preview frame from the preview thread to the UI: one slot behind a mutex,
/// swapped, never copied. The UI also says how large it draws the preview, so frames are decoded no larger than needed.
class FrameBuffer {
public:
    /// Preview thread: puts `frame` in the slot (replacing a frame the UI has not taken) and gets the slot's old buffer
    /// back.
    void publish(PreviewFrame& frame);
    /// Preview thread: waits up to `wait` until the UI has taken the last published frame. False on timeout or `close`.
    bool waitUntilTaken(std::chrono::milliseconds wait);
    /// Wakes a waiting preview thread for good (until `reopen`).
    void close();
    void reopen();

    /// UI: swaps in the newest frame when one was published since the last call. `frame`'s old buffer goes back to the
    /// preview thread for reuse.
    bool take(PreviewFrame& frame);
    /// Forgets a frame not yet taken (the camera was switched), so the view never shows a frame of the previous camera.
    void clear();

    /// UI: the size the preview is drawn at, in physical pixels; 0 × 0 until set.
    void setViewSize(std::uint32_t width, std::uint32_t height) noexcept;
    [[nodiscard]] std::uint32_t viewWidth() const noexcept { return viewWidth_.load(std::memory_order_relaxed); }
    [[nodiscard]] std::uint32_t viewHeight() const noexcept { return viewHeight_.load(std::memory_order_relaxed); }

private:
    std::mutex mutex_;
    std::condition_variable taken_;
    PreviewFrame slot_;
    bool fresh_{false};
    bool closed_{false};
    std::atomic<std::uint32_t> viewWidth_{0};
    std::atomic<std::uint32_t> viewHeight_{0};
};

} // namespace gc::video
