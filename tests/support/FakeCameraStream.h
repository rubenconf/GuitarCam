// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/ports/CameraStream.h"

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <string>
#include <utility>

namespace gc::test {

/// A `CameraStream` that plays a script: `open` returns `openResult`; each `read` takes the next scripted frame size or
/// error, and waits (until `interrupt`) when the script is empty. Thread-safe like the real port: script from the test,
/// reads from the capture thread.
class FakeCameraStream final : public video::CameraStream {
public:
    Expected<void> open(const std::string& deviceId, const video::CameraMode& mode) override
    {
        const std::scoped_lock lock{mutex_};
        ++opens_;
        openedId_ = deviceId;
        openedMode_ = mode;
        interrupted_ = false;
        if (openFailure_) {
            return std::unexpected(*openFailure_);
        }
        return {};
    }

    Expected<void> read(video::CameraPacket& packet) override
    {
        std::unique_lock lock{mutex_};
        changed_.wait(lock, [this] { return interrupted_ || !script_.empty(); });
        if (interrupted_) {
            return std::unexpected(Error{.code = ErrorCode::Cancelled, .message = "interrupted", .context = {}});
        }
        auto step = std::move(script_.front());
        script_.pop_front();
        ++reads_;
        if (!step.has_value()) {
            return std::unexpected(step.error());
        }
        packet.data.assign(step.value().bytes, step.value().fill);
        packet.deviceTimeUs = static_cast<std::int64_t>(reads_) * 33'333;
        return {};
    }

    void close() override
    {
        const std::scoped_lock lock{mutex_};
        ++closes_;
    }

    void interrupt() noexcept override
    {
        {
            const std::scoped_lock lock{mutex_};
            interrupted_ = true;
        }
        changed_.notify_all();
    }

    // --- test controls ---
    void failOpen(std::optional<Error> error)
    {
        const std::scoped_lock lock{mutex_};
        openFailure_ = std::move(error);
    }
    /// Queues frames of `bytes` bytes.
    void frames(int count, std::size_t bytes = 1000)
    {
        {
            const std::scoped_lock lock{mutex_};
            for (int i = 0; i < count; ++i) {
                script_.emplace_back(Frame{.bytes = bytes, .fill = std::byte{0x5A}});
            }
        }
        changed_.notify_all();
    }
    /// Queues a frame the preview decoder fakes refuse (first byte `FakePreviewDecoder::damagedMarker`).
    void damagedFrame()
    {
        {
            const std::scoped_lock lock{mutex_};
            script_.emplace_back(Frame{.bytes = 100, .fill = std::byte{0xDD}});
        }
        changed_.notify_all();
    }
    void failRead(const Error& error, int times = 1)
    {
        {
            const std::scoped_lock lock{mutex_};
            for (int i = 0; i < times; ++i) {
                script_.emplace_back(std::unexpected(error));
            }
        }
        changed_.notify_all();
    }
    [[nodiscard]] int opens() const
    {
        const std::scoped_lock lock{mutex_};
        return opens_;
    }
    [[nodiscard]] int closes() const
    {
        const std::scoped_lock lock{mutex_};
        return closes_;
    }
    [[nodiscard]] std::string openedId() const
    {
        const std::scoped_lock lock{mutex_};
        return openedId_;
    }
    [[nodiscard]] video::CameraMode openedMode() const
    {
        const std::scoped_lock lock{mutex_};
        return openedMode_;
    }

private:
    struct Frame {
        std::size_t bytes;
        std::byte fill;
    };

    mutable std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<Expected<Frame>> script_;
    std::optional<Error> openFailure_;
    bool interrupted_{false};
    int opens_{0};
    int closes_{0};
    int reads_{0};
    std::string openedId_;
    video::CameraMode openedMode_;
};

} // namespace gc::test
