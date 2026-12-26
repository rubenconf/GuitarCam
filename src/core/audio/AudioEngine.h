// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/BackingAudio.h"
#include "core/audio/Chain.h"
#include "core/audio/InputSource.h"
#include "core/audio/PeakMeter.h"
#include "core/audio/SmoothedGain.h"
#include "core/audio/SnapshotPublisher.h"
#include "core/audio/ports/AudioCallback.h"
#include "core/base/RecordingTap.h"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace gc::audio {

/// Counters the main thread polls: the audio thread never logs, it counts.
struct EngineStats {
    std::uint64_t blocks{0};
    std::uint64_t frames{0};
};

/// The two tracks.
enum class TrackId : std::uint8_t {
    Instrument, ///< a device input
    Backing,    ///< the loaded song
};

/// A pair of device outputs (indices into the active outputs) the monitor plays on.
struct OutputPair {
    std::uint16_t left{0};
    std::uint16_t right{1};

    bool operator==(const OutputPair&) const = default;
};

/// The real-time engine: instrument and backing tracks (source, effect chain, fader, mute, meter) →
/// monitor (volume, output pair). Setters are called from the main thread; each value reaches the audio thread through
/// one atomic and is read once per block. The chain reaches it as an immutable snapshot.
///
/// Threads: `prepare` and `release` (device start/stop) and the chain calls run on the main thread; `process` on the
/// audio thread. The engine prepares the chain's processors for the device format: every one at `prepare`, new ones
/// when a chain is set while the device runs; it releases them at `release`.
class AudioEngine final : public AudioCallback {
public:
    /// Silent blocks each new processor runs on the main thread after `prepare`, before it reaches the audio thread.
    static constexpr int warmUpBlocks = 8;

    AudioEngine() = default;
    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;
    AudioEngine(AudioEngine&&) = delete;
    AudioEngine& operator=(AudioEngine&&) = delete;
    ~AudioEngine() override = default;

    void prepare(const DeviceFormat& format) override;
    void process(const AudioIo& io) noexcept override;
    void release() override;

    void setTrackInput(InputSource source) noexcept;
    void setTrackGain(float gain, TrackId id = TrackId::Instrument) noexcept; ///< linear
    void setTrackMuted(bool muted, TrackId id = TrackId::Instrument) noexcept;
    void setMonitorGain(float gain) noexcept; ///< linear
    void setMonitorOutputs(OutputPair outputs) noexcept;

    /// Main thread: replaces the track's chain (empty = none). New processors are prepared first when the device runs.
    void setTrackChain(std::vector<Chain::Slot> slots, TrackId id = TrackId::Instrument);
    /// Main thread, regularly: destroys the replaced chains and songs the audio thread has finished with (and
    /// processors only they held). Returns how many are still waiting. While the device is stopped they wait until it
    /// runs.
    std::size_t collectRetired();
    /// Main thread, only while the device is stopped: drops the track's chain and every replaced one now.
    void clearTrackChain(TrackId id = TrackId::Instrument);
    /// Main thread: the format the engine is prepared for; a zero rate while no device runs.
    [[nodiscard]] DeviceFormat format() const noexcept { return format_; }

    /// Main thread: the track's peaks (after its fader) since the previous call.
    [[nodiscard]] PeakMeter::Peaks takeTrackPeaks(TrackId id = TrackId::Instrument) noexcept;

    /// Main thread: the song of the backing track, at the device rate (null = none). Stops playback.
    void setBacking(std::unique_ptr<const BackingAudio> song);
    /// Main thread: the next block plays the song from `frame`, also when it is already playing.
    void playBacking(std::int64_t frame) noexcept;
    /// Main thread: playback fades out within the faders' ramp.
    void stopBacking() noexcept;
    /// Any thread: the next frame of the song to play; nothing while it does not play (stopped, over, or no song).
    [[nodiscard]] std::optional<std::int64_t> backingPosition() const noexcept;

    /// Any thread.
    [[nodiscard]] EngineStats stats() const noexcept;

    /// Main thread: the next block starts recording into `tap`; that block's first sample is the take's `S0`
    /// (sample-accurate start), and the song starts there if the take has one. `tap` must outlive the
    /// recording: keep it until `recordingReleased()`.
    void startRecording(RecordingTap& tap) noexcept;
    /// Main thread: blocks that start from now on record nothing.
    void stopRecording() noexcept;
    /// Main thread: true when the audio thread no longer touches the last tap — a block has ended since
    /// `stopRecording`, or no device runs.
    [[nodiscard]] bool recordingReleased() const noexcept;

private:
    struct Track {
        std::vector<float> left; // the track's signal, sized in prepare
        std::vector<float> right;
        SmoothedGain gain;
        PeakMeter meter;
        SnapshotPublisher<Chain> chain;
        std::vector<const Processor*> prepared; // main thread: processors prepared for format_
        // Parameters: independent values, so relaxed ordering is enough (realtime-audio rules).
        std::atomic<float> gainTarget{1.0F};
        std::atomic<bool> muted{false};

        [[nodiscard]] float target() const noexcept
        {
            return muted.load(std::memory_order_relaxed) ? 0.0F : gainTarget.load(std::memory_order_relaxed);
        }
        /// Audio thread: chain → fader (mute ramps through it, so it never clicks) → meter.
        void process(std::span<float> blockLeft, std::span<float> blockRight) noexcept;
    };

    [[nodiscard]] Track& track(TrackId id) noexcept { return id == TrackId::Backing ? backing_ : instrument_; }
    void prepareTrack(Track& track);
    void prepareProcessor(Track& track, Processor& processor) const;
    /// Audio thread: fills the block with the song, or silence. `takeStart` is where a take starting in this block
    /// wants it.
    void renderBacking(std::optional<std::int64_t> takeStart, std::span<float> left, std::span<float> right) noexcept;

    DeviceFormat format_{};
    std::int64_t samplePosition_{0}; // audio thread only: the master timeline, first sample of the next block
    Track instrument_;
    Track backing_;
    SmoothedGain monitorGain_;

    // The song and its playback. Commands: a frame to play from, or one of the two constants; the last one before a
    // block wins.
    static constexpr std::int64_t noCommand = -1;
    static constexpr std::int64_t stopCommand = -2;
    static constexpr std::int64_t notPlaying = -1;
    SnapshotPublisher<BackingAudio> song_;
    std::atomic<std::int64_t> backingCommand_{noCommand};
    std::atomic<std::int64_t> backingPosition_{notPlaying}; // written by the audio thread
    SmoothedGain playback_;                                 // audio thread: fades out on stop
    bool stopping_{false};                                  // audio thread

    // Recording handover: the audio thread loads the tap once per block and counts the block when it is done with it,
    // like SnapshotPublisher (sequentially consistent, so a tap is unused once the count passes `tapStoppedAt_`).
    std::atomic<RecordingTap*> recording_{nullptr};
    std::atomic<std::uint64_t> tapBlocks_{0};
    std::uint64_t tapStoppedAt_{0}; // main thread

    // Parameters: independent values, so relaxed ordering is enough (realtime-audio rules).
    std::atomic<std::uint64_t> trackInput_{InputSource::none().pack()};
    std::atomic<float> monitorGainTarget_{1.0F};
    std::atomic<std::uint32_t> monitorOutputs_{1U << 16U};

    // Independent counters read by the main thread: relaxed ordering is enough.
    std::atomic<std::uint64_t> blocks_{0};
    std::atomic<std::uint64_t> frames_{0};
};

} // namespace gc::audio
