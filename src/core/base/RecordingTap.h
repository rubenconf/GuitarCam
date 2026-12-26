// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <rigtorp/SPSCQueue.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace gc {

/// One sample of the track (both sides; a mono input has the same value on both).
struct StereoFrame {
    float left{0.0F};
    float right{0.0F};
};

/// Where the master clock stood at the start of a recorded block: its first sample and the host time the
/// device delivered it. The video recorder places camera frames on the take timeline with these points.
struct ClockPoint {
    std::int64_t samplePosition{0};
    std::int64_t hostTimeNs{0};
};

/// The backing track's part of a take.
struct BackingTap {
    BackingTap(std::int64_t start, std::size_t frames)
        : startFrame(start)
        , queue(frames)
    {}

    /// Where in the song the take starts. It travels with the tap, so the song starts in the take's first block.
    std::int64_t startFrame;
    /// The backing after its chain, fader and mute (`backing.wav`); silence once the song is over.
    rigtorp::SPSCQueue<StereoFrame> queue;
    std::atomic<std::uint64_t> dropped{0};
};

/// The streams of one take, from the audio thread (producer) to the take's writers (consumers).
/// Created on the main thread before the take, handed to `AudioEngine::startRecording`, and kept alive until the engine
/// has let go of it (`AudioEngine::recordingReleased`) and the writers have drained it.
class RecordingTap {
public:
    /// `seconds` of audio at `sampleRate` fit in each audio queue before frames are dropped (and counted).
    /// `backingStart` is where the song starts, when the take has one.
    RecordingTap(double sampleRate, double seconds, std::size_t clockPoints,
        std::optional<std::int64_t> backingStart = std::nullopt)
        : dry(static_cast<std::size_t>(sampleRate * seconds))
        , processed(static_cast<std::size_t>(sampleRate * seconds))
        , clock(clockPoints)
    {
        if (backingStart) {
            backing.emplace(*backingStart, static_cast<std::size_t>(sampleRate * seconds));
        }
    }

    /// The selected input, before the chain (`instrument_dry.wav`).
    rigtorp::SPSCQueue<StereoFrame> dry;
    /// The track after its chain, fader and mute (`instrument.wav`).
    rigtorp::SPSCQueue<StereoFrame> processed;
    /// Only in a take with a backing track.
    std::optional<BackingTap> backing;
    /// One point per recorded block.
    rigtorp::SPSCQueue<ClockPoint> clock;

    /// The take's first sample on the device timeline (`S0`), set by the audio thread in the take's first block; -1
    /// before.
    std::atomic<std::int64_t> startSample{-1};
    /// Frames (or clock points) that did not fit because a writer fell behind; never silently lost.
    std::atomic<std::uint64_t> droppedDry{0};
    std::atomic<std::uint64_t> droppedProcessed{0};
    std::atomic<std::uint64_t> droppedClock{0};
};

} // namespace gc
