// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/video/PhoneSession.h"

#include <algorithm>
#include <utility>

namespace gc::video {

namespace {

/// As a webcam does: no frame for this long is reported, and several in a row are a lost camera.
constexpr std::chrono::seconds previewWait{1};

/// A take whose video ends this much before it lacks its end, whatever the phone says.
constexpr std::chrono::seconds endTolerance{1};

constexpr std::int64_t toNanoseconds(std::chrono::nanoseconds time)
{
    return time.count();
}

Error cancelled()
{
    return {.code = ErrorCode::Cancelled, .message = "Stopped", .context = {}};
}

} // namespace

PhoneSession::PhoneSession(Clock clock)
    : clock_(std::move(clock))
{}

bool PhoneSession::heard(const std::string& page)
{
    if (!isCurrent(page)) {
        return false;
    }
    heardNs_ = clock_();
    return true;
}

bool PhoneSession::connected() const
{
    return serving_ && phone_ && phoneClock_.ready() && clock_() - heardNs_ < toNanoseconds(silenceUntilGone);
}

void PhoneSession::introduce(PhoneIntroduction phone)
{
    {
        const std::scoped_lock lock{mutex_};
        if (!serving_) {
            return;
        }
        if (!phone_ || phone_->page != phone.page) {
            phoneClock_.clear(); // another page counts from another moment
            report_ = {};
            complete_ = true; // what the other one had not sent is lost
            ++revision_;
        }
        phone_ = std::move(phone);
        heardNs_ = clock_();
    }
    changed_.notify_all();
}

std::optional<std::int64_t> PhoneSession::time(const std::string& page, const std::optional<ClockExchange>& previous)
{
    std::optional<std::int64_t> now;
    {
        const std::scoped_lock lock{mutex_};
        if (!heard(page)) {
            return std::nullopt;
        }
        if (previous) {
            phoneClock_.add(*previous);
        }
        now = clock_();
    }
    changed_.notify_all();
    return now;
}

bool PhoneSession::preview(const std::string& page, std::vector<std::byte> jpeg)
{
    {
        const std::scoped_lock lock{mutex_};
        if (!heard(page)) {
            return false;
        }
        preview_ = std::move(jpeg);
        previewReady_ = true;
    }
    changed_.notify_all();
    return true;
}

PhoneOrder PhoneSession::currentOrder() const
{
    PhoneOrder order{.revision = revision_, .take = 0, .fromUs = 0, .untilUs = std::nullopt};
    if (tap_ != nullptr && !complete_ && phoneClock_.ready()) {
        order.take = take_;
        order.fromUs = phoneClock_.phoneTime(fromNs_);
        order.untilUs = untilNs_.transform([this](std::int64_t until) { return phoneClock_.phoneTime(until); });
    }
    return order;
}

std::optional<PhoneOrder> PhoneSession::order(
    const std::string& page, std::uint64_t known, std::chrono::milliseconds wait)
{
    std::unique_lock lock{mutex_};
    if (!heard(page)) {
        return std::nullopt;
    }
    changed_.wait_for(lock, wait, [&] { return !isCurrent(page) || revision_ != known; });
    if (!heard(page)) {
        return std::nullopt;
    }
    return currentOrder();
}

BatchAnswer PhoneSession::video(const std::string& page, PhoneBatch batch)
{
    const std::scoped_lock lock{mutex_};
    if (!heard(page) || tap_ == nullptr || batch.take != take_ || complete_) {
        return BatchAnswer::Unwanted;
    }
    if (batch.number < nextBatch_) {
        return BatchAnswer::Stored; // the answer to the first time was lost
    }
    if (batch.number > nextBatch_ || batch.frames.size() > maxBatchFrames) {
        return BatchAnswer::Unwanted; // a hole: the rest cannot be decoded
    }
    batchNs_ = clock_();
    if (tap_->packets.size() + batch.frames.size() > tap_->packets.capacity()) {
        return BatchAnswer::Full;
    }
    for (auto& frame : batch.frames) {
        lastFrameNs_ = phoneClock_.hostTime(frame.capturedUs);
        tap_->packets.push(TimedPacket{.data = std::move(frame.data), .timeNs = lastFrameNs_, .key = frame.key});
    }
    ++nextBatch_;
    whole_ = batch.last && untilNs_ && lastFrameNs_ >= *untilNs_ - toNanoseconds(endTolerance);
    complete_ = batch.last;
    return BatchAnswer::Stored;
}

bool PhoneSession::report(const std::string& page, const PhoneReport& report)
{
    const std::scoped_lock lock{mutex_};
    if (!heard(page)) {
        return false;
    }
    report_ = report;
    if (tap_ != nullptr && report.skippedFrames > skipped_) {
        tap_->dropped.fetch_add(report.skippedFrames - skipped_, std::memory_order_relaxed);
        skipped_ = report.skippedFrames;
    }
    return true;
}

void PhoneSession::begin()
{
    const std::scoped_lock lock{mutex_};
    serving_ = true;
    phone_.reset();
    phoneClock_.clear();
    report_ = {};
}

void PhoneSession::resume()
{
    const std::scoped_lock lock{mutex_};
    interrupted_ = false;
    previewReady_ = false;
}

void PhoneSession::end()
{
    {
        const std::scoped_lock lock{mutex_};
        serving_ = false;
        phone_.reset();
        complete_ = true;
    }
    changed_.notify_all();
}

PhoneStatus PhoneSession::status() const
{
    const std::scoped_lock lock{mutex_};
    return {.connected = connected(), .phone = phone_.value_or(PhoneIntroduction{}), .report = report_};
}

void PhoneSession::startRecording(VideoTap& tap, std::int64_t fromNs)
{
    {
        const std::scoped_lock lock{mutex_};
        tap_ = &tap;
        fromNs_ = fromNs;
        untilNs_.reset();
        ++take_;
        ++revision_;
        nextBatch_ = 0;
        batchNs_ = clock_();
        lastFrameNs_ = fromNs;
        skipped_ = 0;
        complete_ = false;
        whole_ = false;
    }
    changed_.notify_all();
}

void PhoneSession::stopRecording(std::int64_t untilNs)
{
    {
        const std::scoped_lock lock{mutex_};
        if (tap_ == nullptr || untilNs_) {
            return;
        }
        untilNs_ = untilNs;
        batchNs_ = clock_();
        ++revision_;
    }
    changed_.notify_all();
}

bool PhoneSession::receiving() const
{
    const std::scoped_lock lock{mutex_};
    return tap_ != nullptr && !complete_ && (!untilNs_ || clock_() - batchNs_ < toNanoseconds(silenceUntilGivenUp));
}

bool PhoneSession::endMissing() const
{
    const std::scoped_lock lock{mutex_};
    return tap_ != nullptr && !whole_;
}

void PhoneSession::release()
{
    {
        const std::scoped_lock lock{mutex_};
        if (tap_ == nullptr) {
            return;
        }
        tap_ = nullptr;
        ++revision_;
    }
    changed_.notify_all();
}

Expected<void> PhoneSession::open(const std::string& /*deviceId*/, const CameraMode& /*mode*/)
{
    std::unique_lock lock{mutex_};
    changed_.wait(lock, [this] { return interrupted_ || connected(); });
    if (interrupted_) {
        return std::unexpected(cancelled());
    }
    return {};
}

Expected<void> PhoneSession::read(CameraPacket& packet)
{
    std::unique_lock lock{mutex_};
    const bool woken = changed_.wait_for(lock, previewWait, [this] { return interrupted_ || previewReady_; });
    if (interrupted_) {
        return std::unexpected(cancelled());
    }
    if (!woken) {
        return std::unexpected(
            Error{.code = ErrorCode::DeadlineExceeded, .message = "The phone sends no pictures", .context = {}});
    }
    std::swap(packet.data, preview_);
    previewReady_ = false;
    return {};
}

void PhoneSession::close() {}

void PhoneSession::interrupt() noexcept
{
    {
        const std::scoped_lock lock{mutex_};
        interrupted_ = true;
    }
    changed_.notify_all();
}

} // namespace gc::video
