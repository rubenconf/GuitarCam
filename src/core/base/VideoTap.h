// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <rigtorp/SPSCQueue.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gc {

/// A camera frame, for the recording.
struct TimedPacket {
    std::vector<std::byte> data;
    /// When it arrived or, if the camera says it, when it was captured: steady clock, the host clock of
    /// `ClockPoint::hostTimeNs`.
    std::int64_t timeNs{0};
    bool key{true}; ///< it can be shown without the frames before it
};

/// The camera frames of one take, from whoever receives them (producer, one at a time) to the video recorder
/// (consumer). Created on the main thread before the take and kept until the producer has let go of it (its
/// `stopRecording` returned) and the recorder has drained it.
class VideoTap {
public:
    explicit VideoTap(std::size_t capacity)
        : packets(capacity)
    {}

    rigtorp::SPSCQueue<TimedPacket> packets;
    /// Frames that did not fit because the recorder fell behind.
    std::atomic<std::uint64_t> dropped{0};
};

} // namespace gc
