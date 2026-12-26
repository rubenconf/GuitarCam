// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/StemWriter.h"

#include <algorithm>
#include <span>
#include <utility>

namespace gc::record {

namespace {

/// Frames moved per write: 85 ms at 48 kHz, small enough to keep the queues short.
constexpr std::size_t chunkFrames = 4'096;
/// How long the thread sleeps when every queue is empty.
constexpr std::chrono::milliseconds idleWait{5};

/// Pops up to `left.size()` frames into planar buffers; returns how many.
std::size_t pop(rigtorp::SPSCQueue<StereoFrame>& queue, std::span<float> left, std::span<float> right)
{
    std::size_t count = 0;
    while (count < left.size()) {
        const StereoFrame* frame = queue.front();
        if (frame == nullptr) {
            break;
        }
        left[count] = frame->left;
        right[count] = frame->right;
        queue.pop();
        ++count;
    }
    return count;
}

} // namespace

StemWriter::StemWriter(std::vector<Stem> stems, std::chrono::milliseconds flushInterval)
    : stems_(std::move(stems))
    , flushInterval_(flushInterval)
    , left_(chunkFrames)
    , right_(chunkFrames)
    , thread_([this](const std::stop_token& stop) { run(stop); })
{}

StemWriter::~StemWriter()
{
    finish();
}

void StemWriter::finish()
{
    if (thread_.joinable()) {
        thread_.request_stop();
        thread_.join();
    }
    // Destroying the writers completes the files.
    for (auto& stem : stems_) {
        stem.file.reset();
    }
}

std::optional<Error> StemWriter::error() const
{
    const std::scoped_lock lock{errorMutex_};
    return error_;
}

void StemWriter::fail(Error error)
{
    {
        const std::scoped_lock lock{errorMutex_};
        if (!error_) {
            error_ = std::move(error);
        }
    }
    failed_.store(true, std::memory_order_release);
}

bool StemWriter::drainOnce()
{
    bool any = false;
    const auto left = std::span{left_};
    const auto right = std::span{right_};
    // The audio thread pushes every queue in the same block, so draining them in turn keeps the files level.
    for (auto& stem : stems_) {
        const std::size_t count = pop(stem.queue, left, right);
        if (count == 0) {
            continue;
        }
        any = true;
        if (failed()) {
            continue; // keep emptying the queue so the audio thread never sees it full, but write no more
        }
        auto written =
            stem.file->write(left.first(count), stem.channels == 2 ? right.first(count) : std::span<const float>{});
        if (!written) {
            fail(std::move(written.error()));
        } else if (&stem == &stems_.back()) {
            written_.fetch_add(count, std::memory_order_relaxed);
        }
    }
    return any;
}

void StemWriter::run(const std::stop_token& stop)
{
    auto nextFlush = std::chrono::steady_clock::now() + flushInterval_;
    while (!stop.stop_requested()) {
        if (!drainOnce()) {
            std::this_thread::sleep_for(idleWait);
        }
        if (std::chrono::steady_clock::now() >= nextFlush && !failed()) {
            for (auto& stem : stems_) {
                if (auto flushed = stem.file->flush(); !flushed) {
                    fail(std::move(flushed.error()));
                }
            }
            nextFlush += flushInterval_;
        }
    }
    while (drainOnce()) {
    }
}

} // namespace gc::record
