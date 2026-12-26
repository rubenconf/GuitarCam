// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/video/FrameBuffer.h"

#include <utility>

namespace gc::video {

void FrameBuffer::publish(PreviewFrame& frame)
{
    const std::scoped_lock lock{mutex_};
    std::swap(slot_, frame);
    fresh_ = true;
}

bool FrameBuffer::waitUntilTaken(std::chrono::milliseconds wait)
{
    std::unique_lock lock{mutex_};
    return taken_.wait_for(lock, wait, [this] { return closed_ || !fresh_; }) && !closed_;
}

void FrameBuffer::close()
{
    {
        const std::scoped_lock lock{mutex_};
        closed_ = true;
    }
    taken_.notify_all();
}

void FrameBuffer::reopen()
{
    const std::scoped_lock lock{mutex_};
    closed_ = false;
}

bool FrameBuffer::take(PreviewFrame& frame)
{
    {
        const std::scoped_lock lock{mutex_};
        if (!fresh_) {
            return false;
        }
        std::swap(slot_, frame);
        fresh_ = false;
    }
    taken_.notify_one();
    return true;
}

void FrameBuffer::clear()
{
    {
        const std::scoped_lock lock{mutex_};
        slot_.width = 0;
        slot_.height = 0;
        slot_.pixels.clear();
        fresh_ = false;
    }
    taken_.notify_one();
}

void FrameBuffer::setViewSize(std::uint32_t width, std::uint32_t height) noexcept
{
    viewWidth_.store(width, std::memory_order_relaxed);
    viewHeight_.store(height, std::memory_order_relaxed);
}

} // namespace gc::video
