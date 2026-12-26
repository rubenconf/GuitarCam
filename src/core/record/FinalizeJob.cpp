// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/FinalizeJob.h"

#include <algorithm>
#include <utility>

namespace gc::record {

FinalizeJob::FinalizeJob(MediaFinalizer& finalizer, FinalizePlan plan, double expectedSeconds)
    : thread_([this, &finalizer, plan = std::move(plan), expectedSeconds] { run(finalizer, plan, expectedSeconds); })
{}

FinalizeJob::~FinalizeJob()
{
    cancel();
}

std::optional<Expected<FinalizeOutcome>> FinalizeJob::result() const
{
    const std::scoped_lock lock{mutex_};
    return result_;
}

void FinalizeJob::run(MediaFinalizer& finalizer, const FinalizePlan& plan, double expectedSeconds)
{
    auto outcome = finalizer.finalize(
        plan,
        [this, expectedSeconds](double seconds) {
            if (expectedSeconds > 0.0) {
                progress_.store(std::clamp(seconds / expectedSeconds, 0.0, 1.0), std::memory_order_relaxed);
            }
        },
        [this] { return cancelled_.load(std::memory_order_relaxed); });
    if (outcome) {
        progress_.store(1.0, std::memory_order_relaxed);
    }
    {
        const std::scoped_lock lock{mutex_};
        result_ = std::move(outcome);
    }
    done_.store(true, std::memory_order_release);
}

} // namespace gc::record
