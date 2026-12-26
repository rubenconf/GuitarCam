// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/base/VideoTap.h"
#include "core/video/Camera.h"
#include "core/video/PhoneClock.h"
#include "core/video/ports/CameraStream.h"

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace gc::video {

/// What a phone says when it connects.
struct PhoneIntroduction {
    std::string page; ///< made up by the open page: tells it from any other, and from itself after a reload
    std::string name; ///< shown to the player, e.g. "iPhone"
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::uint32_t fps{30}; ///< frames per second, the most its camera gives and it can compress
    bool h264{false};      ///< it can compress video; otherwise it sends JPEG images
    std::string camera;    ///< for the log: what its camera offers and what it gave when asked
};

/// What the phone is asked to do. The state wanted, not a step: a lost answer is simply asked for again.
struct PhoneOrder {
    std::uint64_t revision{0};           ///< grows with every change
    std::uint64_t take{0};               ///< whose video is wanted; 0 for none
    std::int64_t fromUs{0};              ///< the video wanted, in the phone's clock…
    std::optional<std::int64_t> untilUs; ///< …and its end, once known
};

struct PhoneFrame {
    std::int64_t capturedUs{0}; ///< the phone's clock
    bool key{false};
    std::vector<std::byte> data;
};

/// Some frames of a take, in order. Batches are numbered from 0, so one sent twice is stored once.
struct PhoneBatch {
    std::uint64_t take{0};
    std::uint64_t number{0};
    bool last{false}; ///< nothing follows
    std::vector<PhoneFrame> frames;
};

enum class BatchAnswer : std::uint8_t {
    Stored,   ///< also when it already was
    Full,     ///< no room now: send it again in a moment
    Unwanted, ///< the take does not want video from this page any more
};

/// What the phone tells about itself while it is connected.
struct PhoneReport {
    double fps{0.0};                ///< frames its camera gives
    double waitingSeconds{0.0};     ///< video of the take not sent yet
    std::uint64_t skippedFrames{0}; ///< frames of the take it could not keep, so far
};

struct PhoneStatus {
    bool connected{false};
    PhoneIntroduction phone; ///< the last one that connected
    PhoneReport report;
};

/// The conversation with the phone that is the camera, without the network: the server turns requests into the calls of
/// the first group, the application makes those of the second one, and the preview reads it as one more camera. Nothing
/// is kept after the take. Thread-safe.
class PhoneSession final : public CameraStream {
public:
    using Clock = std::function<std::int64_t()>;

    /// A phone that says nothing for this long is not connected.
    static constexpr std::chrono::seconds silenceUntilGone{5};
    /// After Stop, how long to wait for a phone that sends nothing more.
    static constexpr std::chrono::seconds silenceUntilGivenUp{20};
    /// The most frames in one batch.
    static constexpr std::size_t maxBatchFrames = 120;
    /// The room a tap needs, so that a whole batch always fits in it.
    static constexpr std::size_t tapFrames = 4 * maxBatchFrames;

    explicit PhoneSession(Clock clock);

    // --- The phone, through the server. All but `introduce` fail (false, nothing, Unwanted) for a page that is not the
    // --- last one that connected.

    /// The last page to connect is the camera. One that arrives during a take cannot go on with it.
    void introduce(PhoneIntroduction phone);
    /// Tells the time and learns from the previous question, if there was one.
    std::optional<std::int64_t> time(const std::string& page, const std::optional<ClockExchange>& previous);
    bool preview(const std::string& page, std::vector<std::byte> jpeg);
    /// The present order as soon as it is not `known`, or after `wait`.
    std::optional<PhoneOrder> order(const std::string& page, std::uint64_t known, std::chrono::milliseconds wait);
    BatchAnswer video(const std::string& page, PhoneBatch batch);
    bool report(const std::string& page, const PhoneReport& report);

    // --- The application.

    /// A new conversation.
    void begin();
    /// Before the preview opens it (again): forgets an earlier `interrupt`.
    void resume();
    /// Nobody is served any more: whoever waits returns at once.
    void end();
    [[nodiscard]] PhoneStatus status() const;

    /// The frames captured from `fromNs` (host clock) on go to `tap`, after those needed to decode the first.
    void startRecording(VideoTap& tap, std::int64_t fromNs);
    /// The take ends at `untilNs`; what the phone has not sent yet is still wanted.
    void stopRecording(std::int64_t untilNs);
    /// Video of the take may still come.
    [[nodiscard]] bool receiving() const;
    /// The video does not reach the end of the take (yet, or ever).
    [[nodiscard]] bool endMissing() const;
    /// No frame goes to the tap once this returns.
    void release();

    // --- The preview, as a camera: `open` waits until a phone is connected and its clock is known.

    Expected<void> open(const std::string& deviceId, const CameraMode& mode) override;
    Expected<void> read(CameraPacket& packet) override;
    void close() override;
    void interrupt() noexcept override;

private:
    [[nodiscard]] bool isCurrent(const std::string& page) const { return serving_ && phone_ && phone_->page == page; }
    /// Like `isCurrent`, and notes that the phone is there.
    bool heard(const std::string& page);
    [[nodiscard]] bool connected() const;
    [[nodiscard]] PhoneOrder currentOrder() const;

    Clock clock_;
    mutable std::mutex mutex_;
    std::condition_variable changed_;
    bool serving_{false};
    std::optional<PhoneIntroduction> phone_;
    PhoneClock phoneClock_;
    PhoneReport report_;
    std::int64_t heardNs_{0};

    std::vector<std::byte> preview_;
    bool previewReady_{false};
    bool interrupted_{false};

    std::uint64_t revision_{1};
    std::uint64_t take_{0}; ///< the last one; its video is wanted while `tap_` is set
    VideoTap* tap_{nullptr};
    std::int64_t fromNs_{0};
    std::optional<std::int64_t> untilNs_;
    std::uint64_t nextBatch_{0};
    std::int64_t batchNs_{0};     ///< when the last one came, or the take stopped
    std::int64_t lastFrameNs_{0}; ///< when the last one was captured
    std::uint64_t skipped_{0};
    bool complete_{false}; ///< nothing more will come for this take
    bool whole_{false};    ///< the video reaches the end of the take
};

} // namespace gc::video
