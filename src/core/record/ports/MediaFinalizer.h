// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/record/FinalizePlan.h"

#include <cstdint>
#include <functional>

namespace gc::record {

/// What making the final file reported (stored in `take.json`).
struct FinalizeOutcome {
    std::uint64_t duplicatedFrames{0}; ///< repeated to keep the constant frame rate (the camera sent fewer)
    std::uint64_t droppedFrames{0};    ///< left out to keep it (the camera sent more)
};

/// Driven port: turns a finalize plan into the take's final file. Blocks the calling thread.
class MediaFinalizer {
public:
    /// Seconds of the output made so far.
    using Progress = std::function<void(double seconds)>;
    /// Asked several times a second; true stops the work (the result is then Cancelled).
    using CancelCheck = std::function<bool()>;

    MediaFinalizer() = default;
    MediaFinalizer(const MediaFinalizer&) = delete;
    MediaFinalizer& operator=(const MediaFinalizer&) = delete;
    MediaFinalizer(MediaFinalizer&&) = delete;
    MediaFinalizer& operator=(MediaFinalizer&&) = delete;
    virtual ~MediaFinalizer() = default;

    virtual Expected<FinalizeOutcome> finalize(
        const FinalizePlan& plan, const Progress& onProgress, const CancelCheck& cancelled) = 0;
};

} // namespace gc::record
