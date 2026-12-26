// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace gc::audio {

/// Hands immutable snapshots from the main thread to the one audio thread without locks, and deletes the replaced
/// ones on the main thread once the audio thread can no longer be using them.
///
/// Audio thread, once per block: `const T* s = acquire();` … use `s` … `blockDone();`.
/// Main thread: `publish(...)`, then `collect()` regularly (e.g. on the UI tick) to delete what the audio thread has
/// left. `clear()` deletes everything and may only run while no block is being processed (device stopped).
///
/// Why it is safe with a single audio thread: a block reads the pointer once at its start and counts itself done at
/// its end. After `publish` swaps the pointer, every block that starts later sees the new snapshot; the one block that
/// may still hold the old one ends by bumping the counter. So a snapshot retired when the counter read `n` is unused
/// as soon as the counter exceeds `n`. Sequentially consistent operations order the swap before the counter read.
template <typename T>
class SnapshotPublisher {
public:
    SnapshotPublisher() = default;
    SnapshotPublisher(const SnapshotPublisher&) = delete;
    SnapshotPublisher& operator=(const SnapshotPublisher&) = delete;
    SnapshotPublisher(SnapshotPublisher&&) = delete;
    SnapshotPublisher& operator=(SnapshotPublisher&&) = delete;
    ~SnapshotPublisher() { clear(); }

    /// Main thread. `snapshot` may be null (nothing to process).
    void publish(std::unique_ptr<const T> snapshot)
    {
        const T* const old = current_.exchange(snapshot.release());
        if (old != nullptr) {
            retired_.push_back({.snapshot = std::unique_ptr<const T>{old}, .blocksAtRetire = blocksDone_.load()});
        }
    }

    /// Main thread: deletes the retired snapshots no block can still be using. Returns how many remain.
    std::size_t collect()
    {
        const auto done = blocksDone_.load();
        std::erase_if(retired_, [done](const Retired& entry) { return done > entry.blocksAtRetire; });
        return retired_.size();
    }

    /// Main thread, while no block runs: deletes the current snapshot and every retired one.
    void clear()
    {
        retired_.clear();
        const std::unique_ptr<const T> current{current_.exchange(nullptr)};
    }

    /// Audio thread, at the start of a block.
    [[nodiscard]] const T* acquire() const noexcept { return current_.load(); }

    /// Audio thread, at the end of a block.
    void blockDone() noexcept { blocksDone_.fetch_add(1); }

private:
    struct Retired {
        std::unique_ptr<const T> snapshot;
        std::uint64_t blocksAtRetire;
    };

    std::atomic<const T*> current_{nullptr};
    std::atomic<std::uint64_t> blocksDone_{0};
    std::vector<Retired> retired_; // main thread only
};

} // namespace gc::audio
