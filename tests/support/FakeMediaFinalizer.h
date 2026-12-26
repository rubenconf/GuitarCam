// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/ports/MediaFinalizer.h"

#include <atomic>
#include <chrono>
#include <optional>
#include <thread>

namespace gc::test {

/// Reports progress in `steps` steps of `stepSeconds`, then succeeds, unless cancelled or told to fail.
class FakeMediaFinalizer final : public record::MediaFinalizer {
public:
    int steps{4};
    double stepSeconds{1.0};
    std::chrono::milliseconds stepWait{5};
    std::optional<Error> failure;
    std::atomic<int> runs{0};
    std::atomic<bool> hold{false}; ///< every run waits while it is set (or until it is cancelled)

    Expected<record::FinalizeOutcome> finalize(
        const record::FinalizePlan& /*plan*/, const Progress& onProgress, const CancelCheck& cancelled) override
    {
        ++runs;
        while (hold.load() && !cancelled()) {
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        }
        for (int step = 1; step <= steps; ++step) {
            if (cancelled()) {
                return std::unexpected(Error{.code = ErrorCode::Cancelled, .message = "Stopped", .context = {}});
            }
            std::this_thread::sleep_for(stepWait);
            onProgress(step * stepSeconds);
        }
        if (failure) {
            return std::unexpected(*failure);
        }
        return record::FinalizeOutcome{.duplicatedFrames = 3, .droppedFrames = 1};
    }
};

} // namespace gc::test
