// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/record/FinalizePlan.h"
#include "core/record/ports/MediaFinalizer.h"

#include <atomic>
#include <mutex>
#include <optional>
#include <thread>

namespace gc::record {

/// Makes the take's final file on its own thread: progress for the UI, cancel, and
/// the result once done. Main thread: everything.
class FinalizeJob {
public:
    /// Starts at once. `expectedSeconds` (the take's length) turns ffmpeg's output time into a fraction.
    FinalizeJob(MediaFinalizer& finalizer, FinalizePlan plan, double expectedSeconds);
    FinalizeJob(const FinalizeJob&) = delete;
    FinalizeJob& operator=(const FinalizeJob&) = delete;
    FinalizeJob(FinalizeJob&&) = delete;
    FinalizeJob& operator=(FinalizeJob&&) = delete;
    /// Cancels the work if it still runs, and waits for it.
    ~FinalizeJob();

    void cancel() noexcept { cancelled_.store(true, std::memory_order_relaxed); }
    /// 0 to 1.
    [[nodiscard]] double progress() const noexcept { return progress_.load(std::memory_order_relaxed); }
    [[nodiscard]] bool done() const noexcept { return done_.load(std::memory_order_acquire); }
    /// Set once `done()`.
    [[nodiscard]] std::optional<Expected<FinalizeOutcome>> result() const;

private:
    void run(MediaFinalizer& finalizer, const FinalizePlan& plan, double expectedSeconds);

    std::atomic<double> progress_{0.0};
    std::atomic<bool> cancelled_{false};
    std::atomic<bool> done_{false};
    mutable std::mutex mutex_; // guards result_
    std::optional<Expected<FinalizeOutcome>> result_;
    std::jthread thread_;
};

} // namespace gc::record
