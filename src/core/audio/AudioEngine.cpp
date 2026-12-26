// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/AudioEngine.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <functional>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace gc::audio {

namespace {

constexpr std::uint32_t packOutputs(OutputPair outputs) noexcept
{
    return static_cast<std::uint32_t>(outputs.left) | (static_cast<std::uint32_t>(outputs.right) << 16U);
}

constexpr OutputPair unpackOutputs(std::uint32_t packed) noexcept
{
    return {.left = static_cast<std::uint16_t>(packed & 0xFFFFU), .right = static_cast<std::uint16_t>(packed >> 16U)};
}

/// Pushes a block into a take's queue; frames that do not fit are counted, never waited for.
void record(rigtorp::SPSCQueue<StereoFrame>& queue, std::atomic<std::uint64_t>& dropped, std::span<const float> left,
    std::span<const float> right) noexcept
{
    std::uint64_t lost = 0;
    for (std::size_t i = 0; i < left.size(); ++i) {
        if (!queue.try_push(StereoFrame{.left = left[i], .right = right[i]})) {
            ++lost;
        }
    }
    if (lost != 0) {
        dropped.fetch_add(lost, std::memory_order_relaxed);
    }
}

} // namespace

void AudioEngine::Track::process(std::span<float> blockLeft, std::span<float> blockRight) noexcept
{
    if (const Chain* const effects = chain.acquire(); effects != nullptr) {
        effects->process(blockLeft, blockRight);
    }
    gain.apply(target(), blockLeft, blockRight);
    meter.measure(blockLeft, blockRight);
}

void AudioEngine::prepare(const DeviceFormat& format)
{
    format_ = format;
    prepareTrack(instrument_);
    prepareTrack(backing_);
    samplePosition_ = 0;
    monitorGain_ = SmoothedGain{monitorGainTarget_.load(std::memory_order_relaxed)};
    monitorGain_.prepare(format.sampleRate);
    backingCommand_.store(noCommand);
    backingPosition_.store(notPlaying, std::memory_order_relaxed);
    blocks_.store(0, std::memory_order_relaxed);
    frames_.store(0, std::memory_order_relaxed);
}

void AudioEngine::prepareTrack(Track& track)
{
    track.prepared.clear();
    if (const Chain* const chain = track.chain.acquire(); chain != nullptr) {
        for (const auto& slot : chain->slots()) {
            prepareProcessor(track, *slot.processor);
        }
    }
    track.left.assign(format_.maxBlockFrames, 0.0F);
    track.right.assign(format_.maxBlockFrames, 0.0F);
    track.gain = SmoothedGain{track.target()};
    track.gain.prepare(format_.sampleRate);
}

void AudioEngine::process(const AudioIo& io) noexcept
{
    assert(io.frames <= format_.maxBlockFrames);
    const auto left = std::span{instrument_.left}.first(io.frames);
    const auto right = std::span{instrument_.right}.first(io.frames);
    const auto backingLeft = std::span{backing_.left}.first(io.frames);
    const auto backingRight = std::span{backing_.right}.first(io.frames);

    // 1. commands: the take this block records into, if any; its first block is the take's start (S0).
    RecordingTap* const tap = recording_.load();
    std::optional<std::int64_t> songStart;
    if (tap != nullptr) {
        std::int64_t notStarted = -1;
        const bool first =
            tap->startSample.compare_exchange_strong(notStarted, samplePosition_, std::memory_order_relaxed);
        if (first && tap->backing) {
            songStart = tap->backing->startFrame;
        }
        if (!tap->clock.try_push(ClockPoint{.samplePosition = samplePosition_, .hostTimeNs = io.hostTimeNs})) {
            tap->droppedClock.fetch_add(1, std::memory_order_relaxed);
        }
    }

    // 2. instrument track: input (recorded dry) → chain → fader.
    renderInput(InputSource::unpack(trackInput_.load(std::memory_order_relaxed)), io.inputs, left, right);
    if (tap != nullptr) {
        record(tap->dry, tap->droppedDry, left, right);
    }
    instrument_.process(left, right);
    if (tap != nullptr) {
        record(tap->processed, tap->droppedProcessed, left, right);
    }

    // 3. backing track: song → chain → fader. The chain also runs while the song is silent, so its tails ring out.
    renderBacking(songStart, backingLeft, backingRight);
    backing_.process(backingLeft, backingRight);
    if (tap != nullptr && tap->backing) {
        record(tap->backing->queue, tap->backing->dropped, backingLeft, backingRight);
    }

    // 4. monitor: both tracks together, volume, then the chosen output pair; every other output is silent.
    std::ranges::transform(left, backingLeft, left.begin(), std::plus{});
    std::ranges::transform(right, backingRight, right.begin(), std::plus{});
    monitorGain_.apply(monitorGainTarget_.load(std::memory_order_relaxed), left, right);
    const auto outputs = unpackOutputs(monitorOutputs_.load(std::memory_order_relaxed));
    for (std::size_t channel = 0; channel < io.outputs.size(); ++channel) {
        const auto destination = std::span{io.outputs[channel], io.frames};
        if (channel == outputs.left && channel == outputs.right) {
            // A device with a single output: both sides, mixed.
            std::ranges::transform(left, right, destination.begin(), [](float l, float r) { return 0.5F * (l + r); });
        } else if (channel == outputs.left) {
            std::ranges::copy(left, destination.begin());
        } else if (channel == outputs.right) {
            std::ranges::copy(right, destination.begin());
        } else {
            std::ranges::fill(destination, 0.0F);
        }
    }

    // 5. advance
    samplePosition_ += static_cast<std::int64_t>(io.frames);
    blocks_.fetch_add(1, std::memory_order_relaxed);
    frames_.fetch_add(io.frames, std::memory_order_relaxed);
    instrument_.chain.blockDone();
    backing_.chain.blockDone();
    song_.blockDone();
    tapBlocks_.fetch_add(1);
}

void AudioEngine::renderBacking(
    std::optional<std::int64_t> takeStart, std::span<float> left, std::span<float> right) noexcept
{
    std::int64_t position = backingPosition_.load(std::memory_order_relaxed);
    const std::int64_t command = takeStart.value_or(backingCommand_.exchange(noCommand));
    if (command >= 0) {
        position = command;
        playback_ = SmoothedGain{1.0F}; // no fade in: the first note keeps its attack
        playback_.prepare(format_.sampleRate);
        stopping_ = false;
    } else if (command == stopCommand) {
        stopping_ = true;
    }

    std::size_t played = 0;
    const BackingAudio* const song = song_.acquire();
    if (position >= 0 && song != nullptr && std::cmp_less(position, song->left.size())) {
        const auto from = static_cast<std::size_t>(position);
        played = std::min(left.size(), song->left.size() - from);
        std::ranges::copy(std::span{song->left}.subspan(from, played), left.begin());
        std::ranges::copy(std::span{song->right}.subspan(from, played), right.begin());
    }
    std::ranges::fill(left.subspan(played), 0.0F);
    std::ranges::fill(right.subspan(played), 0.0F);
    playback_.apply(stopping_ ? 0.0F : 1.0F, left, right);

    const bool over = played < left.size() || (stopping_ && playback_.current() == 0.0F);
    backingPosition_.store(over ? notPlaying : position + static_cast<std::int64_t>(played), std::memory_order_relaxed);
}

void AudioEngine::setBacking(std::unique_ptr<const BackingAudio> song)
{
    stopBacking();
    if (format_.sampleRate <= 0.0) {
        song_.clear(); // no block will run to let go of it, and songs are large
    }
    song_.publish(std::move(song));
}

void AudioEngine::playBacking(std::int64_t frame) noexcept
{
    backingCommand_.store(std::max<std::int64_t>(frame, 0));
}

void AudioEngine::stopBacking() noexcept
{
    backingCommand_.store(stopCommand);
}

std::optional<std::int64_t> AudioEngine::backingPosition() const noexcept
{
    const auto position = backingPosition_.load(std::memory_order_relaxed);
    return position == notPlaying ? std::nullopt : std::optional{position};
}

void AudioEngine::startRecording(RecordingTap& tap) noexcept
{
    recording_.store(&tap);
}

void AudioEngine::stopRecording() noexcept
{
    recording_.store(nullptr);
    tapStoppedAt_ = tapBlocks_.load();
}

bool AudioEngine::recordingReleased() const noexcept
{
    return recording_.load() == nullptr && (format_.sampleRate <= 0.0 || tapBlocks_.load() > tapStoppedAt_);
}

void AudioEngine::release()
{
    for (auto* const released : {&instrument_, &backing_}) {
        if (const Chain* const chain = released->chain.acquire(); chain != nullptr) {
            for (const auto& slot : chain->slots()) {
                slot.processor->release();
            }
        }
        released->prepared.clear();
    }
    backingPosition_.store(notPlaying, std::memory_order_relaxed);
    format_ = DeviceFormat{};
}

void AudioEngine::setTrackChain(std::vector<Chain::Slot> slots, TrackId id)
{
    auto& changed = track(id);
    // Forget processors that leave the chain: a later processor may reuse the address of a destroyed one.
    std::erase_if(changed.prepared, [&slots](const Processor* processor) {
        return std::ranges::none_of(
            slots, [processor](const Chain::Slot& slot) { return slot.processor.get() == processor; });
    });
    if (format_.sampleRate > 0.0) {
        for (const auto& slot : slots) {
            prepareProcessor(changed, *slot.processor);
        }
    }
    changed.chain.publish(slots.empty() ? nullptr : std::make_unique<const Chain>(std::move(slots)));
}

std::size_t AudioEngine::collectRetired()
{
    return instrument_.chain.collect() + backing_.chain.collect() + song_.collect();
}

void AudioEngine::clearTrackChain(TrackId id)
{
    track(id).prepared.clear();
    track(id).chain.clear();
}

void AudioEngine::prepareProcessor(Track& track, Processor& processor) const
{
    if (std::ranges::contains(track.prepared, &processor)) {
        return;
    }
    processor.prepare(format_.sampleRate, format_.maxBlockFrames);
    // Plugins may allocate in their first blocks (seen with real VST3 reverbs): run them here, on the main thread and
    // before they reach the audio thread, so the first live blocks are real-time safe.
    std::vector<float> left(format_.maxBlockFrames, 0.0F);
    std::vector<float> right(format_.maxBlockFrames, 0.0F);
    const std::array<float*, 2> channels{left.data(), right.data()};
    for (int block = 0; block < warmUpBlocks; ++block) {
        processor.process(std::span{channels}.first(std::min<std::size_t>(processor.channels(), 2)), left.size());
    }
    track.prepared.push_back(&processor);
}

void AudioEngine::setTrackInput(InputSource source) noexcept
{
    trackInput_.store(source.pack(), std::memory_order_relaxed);
}

void AudioEngine::setTrackGain(float gain, TrackId id) noexcept
{
    track(id).gainTarget.store(gain, std::memory_order_relaxed);
}

void AudioEngine::setTrackMuted(bool muted, TrackId id) noexcept
{
    track(id).muted.store(muted, std::memory_order_relaxed);
}

void AudioEngine::setMonitorGain(float gain) noexcept
{
    monitorGainTarget_.store(gain, std::memory_order_relaxed);
}

void AudioEngine::setMonitorOutputs(OutputPair outputs) noexcept
{
    monitorOutputs_.store(packOutputs(outputs), std::memory_order_relaxed);
}

PeakMeter::Peaks AudioEngine::takeTrackPeaks(TrackId id) noexcept
{
    return track(id).meter.take();
}

EngineStats AudioEngine::stats() const noexcept
{
    return EngineStats{
        .blocks = blocks_.load(std::memory_order_relaxed), .frames = frames_.load(std::memory_order_relaxed)};
}

} // namespace gc::audio
