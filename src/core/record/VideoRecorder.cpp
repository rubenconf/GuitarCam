// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/VideoRecorder.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <utility>

namespace gc::record {

namespace {

/// How long the thread sleeps when nothing is ready.
constexpr std::chrono::milliseconds idleWait{5};

/// Frames sent over a network come when they can, so any moment of the take may be asked for: points spaced out to keep
/// hours of them in a few megabytes.
constexpr std::int64_t clockWindowNs = 6LL * 3600 * 1'000'000'000;
constexpr std::int64_t clockSpacingNs = 50'000'000;

} // namespace

VideoRecorder::VideoRecorder(
    RecordingTap& audio, VideoTap& video, VideoSink& sink, double sampleRate, VideoCoding coding)
    : audio_(audio)
    , video_(video)
    , sink_(sink)
    , sampleRate_(sampleRate)
    , keepsLeadIn_(coding == VideoCoding::H264)
    , thread_([this](const std::stop_token& stop) { run(stop); })
{}

VideoRecorder::~VideoRecorder()
{
    finish();
}

void VideoRecorder::finish()
{
    if (thread_.joinable()) {
        thread_.request_stop();
        thread_.join();
    }
    if (!finished_.exchange(true)) {
        if (auto closed = sink_.close(); !closed) {
            fail(std::move(closed.error()));
        }
    }
}

VideoRecorderStats VideoRecorder::stats() const noexcept
{
    const std::int64_t first = firstPosition_.load(std::memory_order_relaxed);
    return {.written = written_.load(std::memory_order_relaxed),
        .beforeStart = beforeStart_.load(std::memory_order_relaxed),
        .firstPosition = first == noPosition ? std::nullopt : std::optional{first}};
}

std::optional<Error> VideoRecorder::error() const
{
    const std::scoped_lock lock{errorMutex_};
    return error_;
}

void VideoRecorder::fail(Error error)
{
    {
        const std::scoped_lock lock{errorMutex_};
        if (!error_) {
            error_ = std::move(error);
        }
    }
    failed_.store(true, std::memory_order_release);
}

bool VideoRecorder::step()
{
    if (!track_) {
        const std::int64_t start = audio_.startSample.load(std::memory_order_relaxed);
        if (start < 0) {
            return false; // the take's first audio block has not run yet: frames wait in the queue
        }
        track_.emplace(sampleRate_, start, ClockTrack::Memory{.windowNs = clockWindowNs, .spacingNs = clockSpacingNs});
    }
    // Clock points first, so the frame below is placed with everything known up to now.
    while (const ClockPoint* point = audio_.clock.front()) {
        track_->add(*point);
        audio_.clock.pop();
    }
    TimedPacket* packet = video_.packets.front();
    if (packet == nullptr || track_->empty()) {
        return false;
    }
    const std::int64_t position = track_->takePosition(packet->timeNs);
    const bool tooEarly = keepsLeadIn_ ? lastPosition_ == noPosition && !packet->key : position < 0;
    if (tooEarly) {
        beforeStart_.fetch_add(1, std::memory_order_relaxed);
    } else if (!failed()) {
        // Two frames read back to back may land on the same sample: positions must increase.
        lastPosition_ = lastPosition_ == noPosition ? position : std::max(position, lastPosition_ + 1);
        if (auto written = sink_.write(packet->data, lastPosition_, packet->key); !written) {
            fail(std::move(written.error()));
        } else {
            if (written_.fetch_add(1, std::memory_order_relaxed) == 0) {
                firstPosition_.store(lastPosition_, std::memory_order_relaxed);
            }
        }
    }
    video_.packets.pop();
    return true;
}

void VideoRecorder::run(const std::stop_token& stop)
{
    while (!stop.stop_requested()) {
        if (!step()) {
            std::this_thread::sleep_for(idleWait);
        }
    }
    while (step()) {
    }
}

} // namespace gc::record
