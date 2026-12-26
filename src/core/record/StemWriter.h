// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/base/RecordingTap.h"
#include "core/record/ports/AudioFileWriter.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace gc::record {

/// One stem of the take: the queue the audio thread fills and the file it goes to.
struct Stem {
    rigtorp::SPSCQueue<StereoFrame>& queue;
    std::unique_ptr<AudioFileWriter> file;
    int channels{2}; ///< 1 writes only the left side
};

/// The take's stem writer thread: drains each queue into its file, exactly the frames the audio
/// thread pushed, and refreshes the files' headers every few seconds so a crash leaves them readable.
/// Main thread: construct, `finish`, `framesWritten`, `error`.
class StemWriter {
public:
    /// How often the headers are refreshed by default.
    static constexpr std::chrono::milliseconds defaultFlushInterval{2'000};

    /// At least one stem; the queues must outlive the writer.
    explicit StemWriter(std::vector<Stem> stems, std::chrono::milliseconds flushInterval = defaultFlushInterval);
    StemWriter(const StemWriter&) = delete;
    StemWriter& operator=(const StemWriter&) = delete;
    StemWriter(StemWriter&&) = delete;
    StemWriter& operator=(StemWriter&&) = delete;
    /// Same as `finish`.
    ~StemWriter();

    /// Call once the engine has let go of the tap: writes what is left, completes both files and ends the thread.
    void finish();

    /// Frames written to each file so far (the same for all unless one failed). Any thread.
    [[nodiscard]] std::uint64_t framesWritten() const noexcept { return written_.load(std::memory_order_relaxed); }
    /// The first write that failed (disk full…); the take must stop. Writing stops at that point.
    [[nodiscard]] std::optional<Error> error() const;
    [[nodiscard]] bool failed() const noexcept { return failed_.load(std::memory_order_acquire); }

private:
    void run(const std::stop_token& stop);
    /// Moves what is queued now into the files; false when nothing was queued.
    bool drainOnce();
    void fail(Error error);

    std::vector<Stem> stems_;
    std::chrono::milliseconds flushInterval_;
    std::vector<float> left_; // writer thread only: one chunk, planar
    std::vector<float> right_;
    std::atomic<std::uint64_t> written_{0};
    std::atomic<bool> failed_{false};
    mutable std::mutex errorMutex_;
    std::optional<Error> error_;
    std::jthread thread_;
};

} // namespace gc::record
