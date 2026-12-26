// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/ports/Processor.h"

#include <atomic>
#include <memory>
#include <span>
#include <vector>

namespace gc::audio {

/// An immutable, ordered list of processors, built on the main thread and handed to the audio thread through a
/// `SnapshotPublisher`. The chain shares ownership of its processors, so one that is removed
/// is destroyed only when the last chain using it is collected on the main thread. Bypass flags are shared with the
/// main thread: bypassing needs no new chain.
class Chain {
public:
    struct Slot {
        std::shared_ptr<Processor> processor;
        std::shared_ptr<const std::atomic<bool>> bypassed;
    };

    explicit Chain(std::vector<Slot> slots)
        : slots_{std::move(slots)}
    {}

    [[nodiscard]] std::span<const Slot> slots() const noexcept { return slots_; }

    /// Audio thread: runs the slots that are not bypassed, in order, in place over a stereo pair. A mono processor
    /// gets the mix of both sides and its result goes to both.
    void process(std::span<float> left, std::span<float> right) const noexcept;

private:
    std::vector<Slot> slots_;
};

} // namespace gc::audio
