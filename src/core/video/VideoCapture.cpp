// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/video/VideoCapture.h"

#include <algorithm>
#include <deque>
#include <utility>

namespace gc::video {

namespace {

constexpr std::int64_t nanosecondsPerSecond = 1'000'000'000;

} // namespace

std::int64_t VideoCapture::steadyNanoseconds()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

VideoCapture::VideoCapture(CameraStream& stream, Clock clock)
    : stream_(stream)
    , clock_(std::move(clock))
{}

VideoCapture::~VideoCapture()
{
    stop();
}

void VideoCapture::start(std::string deviceId, CameraMode mode)
{
    stop();
    {
        const std::scoped_lock lock{mutex_};
        error_.reset();
        hasNewest_ = false;
        newest_.number = 0;
        stopping_ = false;
    }
    frames_.store(0, std::memory_order_relaxed);
    measuredFps_.store(0.0, std::memory_order_relaxed);
    lateFrames_.store(0, std::memory_order_relaxed);
    status_.store(CaptureStatus::Opening, std::memory_order_release);
    thread_ = std::jthread{[this, id = std::move(deviceId), mode = std::move(mode)](
                               const std::stop_token& token) { run(id, mode, token); }};
}

void VideoCapture::stop()
{
    if (thread_.joinable()) {
        thread_.request_stop();
        stream_.interrupt();
        {
            const std::scoped_lock lock{mutex_};
            stopping_ = true;
        }
        newFrame_.notify_all();
        thread_.join();
    }
    const auto status = status_.load(std::memory_order_acquire);
    if (status != CaptureStatus::OpenFailed && status != CaptureStatus::Lost) {
        status_.store(CaptureStatus::Stopped, std::memory_order_release);
    }
}

std::optional<Error> VideoCapture::error() const
{
    const std::scoped_lock lock{mutex_};
    return error_;
}

CaptureStats VideoCapture::stats() const noexcept
{
    return {.frames = frames_.load(std::memory_order_relaxed),
        .measuredFps = measuredFps_.load(std::memory_order_relaxed),
        .lateFrames = lateFrames_.load(std::memory_order_relaxed)};
}

bool VideoCapture::takeNewest(Frame& frame, std::chrono::milliseconds wait)
{
    std::unique_lock lock{mutex_};
    const auto newer = [&] { return stopping_ || hasNewest_; };
    if (!newFrame_.wait_for(lock, wait, newer) || stopping_) {
        return false;
    }
    std::swap(frame, newest_);
    hasNewest_ = false;
    return true;
}

void VideoCapture::fail(Error error, CaptureStatus status)
{
    {
        const std::scoped_lock lock{mutex_};
        error_ = std::move(error);
    }
    status_.store(status, std::memory_order_release);
}

void VideoCapture::startRecording(VideoTap& tap)
{
    const std::scoped_lock lock{recordingMutex_};
    recording_ = &tap;
}

void VideoCapture::stopRecording()
{
    const std::scoped_lock lock{recordingMutex_};
    recording_ = nullptr;
}

void VideoCapture::deliver(CameraPacket& packet, std::int64_t arrival)
{
    const auto number = frames_.fetch_add(1, std::memory_order_relaxed) + 1;
    {
        const std::scoped_lock lock{recordingMutex_};
        if (recording_ != nullptr &&
            !recording_->packets.try_push(TimedPacket{.data = packet.data, .timeNs = arrival})) {
            recording_->dropped.fetch_add(1, std::memory_order_relaxed);
        }
    }
    {
        const std::scoped_lock lock{mutex_};
        std::swap(newest_.packet, packet); // the reader gets the old buffer back to fill
        newest_.arrivalNs = arrival;
        newest_.number = number;
        hasNewest_ = true;
    }
    newFrame_.notify_one();
}

void VideoCapture::run(const std::string& deviceId, const CameraMode& mode, const std::stop_token& stop)
{
    if (auto opened = stream_.open(deviceId, mode); !opened) {
        if (!stop.stop_requested()) {
            fail(std::move(opened.error()), CaptureStatus::OpenFailed);
        }
        stream_.close();
        return;
    }
    status_.store(CaptureStatus::Running, std::memory_order_release);

    CameraPacket packet;
    std::deque<std::int64_t> lastSecond; // arrival times of the frames of the last second
    int lateInARow = 0;
    while (!stop.stop_requested()) {
        auto read = stream_.read(packet);
        if (!read) {
            if (read.error().code == ErrorCode::Cancelled || stop.stop_requested()) {
                break;
            }
            if (read.error().code == ErrorCode::DeadlineExceeded) {
                lateFrames_.fetch_add(1, std::memory_order_relaxed);
                if (++lateInARow < lateFramesUntilLost) {
                    continue;
                }
            }
            fail(std::move(read.error()), CaptureStatus::Lost);
            break;
        }
        lateInARow = 0;
        const auto now = clock_();
        lastSecond.push_back(now);
        while (!lastSecond.empty() && now - lastSecond.front() >= nanosecondsPerSecond) {
            lastSecond.pop_front();
        }
        measuredFps_.store(static_cast<double>(lastSecond.size()), std::memory_order_relaxed);
        deliver(packet, now);
    }
    stream_.close();
}

} // namespace gc::video
