// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/AudioEngine.h"

#include "core/audio/InputSource.h"
#include "support/AllocationGuard.h"
#include "support/FakeAudioDevice.h"
#include "support/FakeProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <memory>
#include <new>
#include <span>
#include <vector>

using gc::audio::InputSource;
using gc::test::FakeProcessor;

namespace {

constexpr gc::audio::DeviceFormat format{
    .sampleRate = 48'000.0, .maxBlockFrames = 512, .inputChannels = 2, .outputChannels = 4};

// Block sizes a device may deliver, including the smallest, a typical ASIO size and the prepared maximum.
constexpr std::array<std::size_t, 6> blockSizes{1, 32, 128, 64, 512, 7};

// More than the 20 ms gain ramp at 48 kHz, so values have settled after it.
constexpr std::size_t settle = 1'024;

bool allEqual(std::span<const float> samples, float value)
{
    return std::ranges::all_of(samples, [value](float s) { return s == value; });
}

/// An engine on a fake device whose inputs carry constants: input 1 = 0.5, input 2 = -0.25.
struct Rig {
    gc::audio::AudioEngine engine;
    gc::test::FakeAudioDevice device{format};

    Rig()
    {
        REQUIRE(device.open("", engine).has_value());
        std::ranges::fill(device.input(0), 0.5F);
        std::ranges::fill(device.input(1), -0.25F);
    }

    /// Runs enough blocks for every ramp to finish, then one block of `frames`.
    void runSettled(std::size_t frames = 128)
    {
        for (std::size_t done = 0; done < settle; done += 128) {
            device.runBlock(128);
        }
        device.runBlock(frames);
    }

    [[nodiscard]] std::span<const float> out(std::size_t channel, std::size_t frames = 128) const
    {
        return device.output(channel).first(frames);
    }
};

gc::audio::Chain::Slot slot(std::shared_ptr<FakeProcessor> processor)
{
    return {.processor = std::move(processor), .bypassed = std::make_shared<std::atomic<bool>>(false)};
}

} // namespace

TEST_CASE("The engine is prepared when the device opens and released when it closes", "[engine]")
{
    gc::audio::AudioEngine engine;
    gc::test::FakeAudioDevice device{format};

    REQUIRE(device.open("", engine).has_value());
    device.runBlock(128);
    device.close();

    CHECK(engine.stats().blocks == 1);
}

TEST_CASE("A new engine plays nothing until an input is chosen", "[engine]")
{
    Rig rig;

    for (const std::size_t frames : blockSizes) {
        rig.device.runBlock(frames);
        for (std::size_t channel = 0; channel < format.outputChannels; ++channel) {
            CHECK(allEqual(rig.out(channel, frames), 0.0F));
        }
    }
}

TEST_CASE("A mono input is heard on both monitor outputs", "[engine]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::mono(1));

    rig.runSettled();

    CHECK(allEqual(rig.out(0), -0.25F));
    CHECK(allEqual(rig.out(1), -0.25F));
    CHECK(allEqual(rig.out(2), 0.0F));
    CHECK(allEqual(rig.out(3), 0.0F));
}

TEST_CASE("The monitor plays on the chosen output pair only", "[engine]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::stereo(0, 1));
    rig.engine.setMonitorOutputs({.left = 2, .right = 3});

    rig.runSettled();

    CHECK(allEqual(rig.out(0), 0.0F));
    CHECK(allEqual(rig.out(1), 0.0F));
    CHECK(allEqual(rig.out(2), 0.5F));
    CHECK(allEqual(rig.out(3), -0.25F));
}

TEST_CASE("A single output plays both sides mixed", "[engine]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::stereo(0, 1));
    rig.engine.setMonitorOutputs({.left = 0, .right = 0});

    rig.runSettled();

    CHECK(allEqual(rig.out(0), 0.125F));
    CHECK(allEqual(rig.out(1), 0.0F));
}

TEST_CASE("An output pair the device does not have plays nothing", "[engine]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::mono(0));
    rig.engine.setMonitorOutputs({.left = 8, .right = 9});

    rig.runSettled();

    for (std::size_t channel = 0; channel < format.outputChannels; ++channel) {
        CHECK(allEqual(rig.out(channel), 0.0F));
    }
}

TEST_CASE("Track fader and monitor volume multiply", "[engine]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::mono(0));
    rig.engine.setTrackGain(0.5F);
    rig.engine.setMonitorGain(0.5F);

    rig.runSettled();

    CHECK(allEqual(rig.out(0), 0.125F));
    CHECK(allEqual(rig.out(1), 0.125F));
}

TEST_CASE("Mute silences the track through a ramp, and unmute brings it back", "[engine]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::mono(0));
    rig.runSettled();

    rig.engine.setTrackMuted(true);
    rig.device.runBlock(128);
    const auto firstMutedBlock = rig.out(0);
    CHECK(firstMutedBlock.front() < 0.5F);
    CHECK(firstMutedBlock.front() > 0.49F); // a ramp, not a jump
    rig.runSettled();
    CHECK(allEqual(rig.out(0), 0.0F));

    rig.engine.setTrackMuted(false);
    rig.runSettled();
    CHECK(allEqual(rig.out(0), 0.5F));
}

TEST_CASE("The engine counts the blocks and frames it processed", "[engine]")
{
    gc::audio::AudioEngine engine;
    gc::test::FakeAudioDevice device{format};
    REQUIRE(device.open("", engine).has_value());

    for (const std::size_t frames : blockSizes) {
        device.runBlock(frames);
    }

    CHECK(engine.stats().blocks == blockSizes.size());
    CHECK(engine.stats().frames == 1 + 32 + 128 + 64 + 512 + 7);
}

TEST_CASE("The allocation guard counts allocations on its thread", "[realtime]")
{
    const gc::test::AllocationGuard guard;
    void* memory = ::operator new(16);
    ::operator delete(memory);

    CHECK(guard.allocations() == 1);
}

TEST_CASE("The engine never allocates while processing", "[realtime]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::stereo(0, 1));
    rig.engine.setTrackGain(0.7F);
    rig.engine.setMonitorOutputs({.left = 1, .right = 2});

    const gc::test::AllocationGuard guard;
    for (const std::size_t frames : blockSizes) {
        rig.device.runBlock(frames);
    }
    rig.engine.setTrackMuted(true);
    rig.device.runBlock(64);

    CHECK(guard.allocations() == 0);
}

TEST_CASE("The chain runs between the input and the track fader", "[engine][chain]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::mono(0));
    rig.engine.setTrackGain(0.5F);

    rig.engine.setTrackChain({slot(std::make_shared<FakeProcessor>(2, 3.0F))});
    rig.runSettled();

    CHECK(allEqual(rig.out(0), 0.75F)); // 0.5 input × 3 chain × 0.5 fader
    CHECK(allEqual(rig.out(1), 0.75F));
}

TEST_CASE("Chain processors are prepared for the running device, once", "[engine][chain]")
{
    Rig rig;
    auto first = std::make_shared<FakeProcessor>();
    auto second = std::make_shared<FakeProcessor>();

    rig.engine.setTrackChain({slot(first)});
    rig.engine.setTrackChain({slot(first), slot(second)});

    CHECK(first->prepares() == 1);
    CHECK(second->prepares() == 1);
    CHECK(second->sampleRate() == format.sampleRate);
    CHECK(second->maxFrames() == format.maxBlockFrames);
}

TEST_CASE("A new processor is warmed up with silence before the audio thread runs it", "[engine][chain]")
{
    Rig rig;
    auto processor = std::make_shared<FakeProcessor>();

    rig.engine.setTrackChain({slot(processor)});

    CHECK(processor->blocks() == gc::audio::AudioEngine::warmUpBlocks);
}

TEST_CASE(
    "A chain set while the device is stopped is prepared when it starts and released when it stops", "[engine][chain]")
{
    gc::audio::AudioEngine engine;
    gc::test::FakeAudioDevice device{format};
    auto processor = std::make_shared<FakeProcessor>();

    engine.setTrackChain({slot(processor)});
    CHECK(processor->prepares() == 0);
    REQUIRE(device.open("", engine).has_value());
    CHECK(processor->prepares() == 1);
    device.close();
    CHECK(processor->releases() == 1);
    REQUIRE(device.open("", engine).has_value());
    CHECK(processor->prepares() == 2);
}

TEST_CASE(
    "A removed processor is destroyed on the main thread after the audio thread is done with it", "[engine][chain]")
{
    Rig rig;
    auto processor = std::make_shared<FakeProcessor>();
    const std::weak_ptr<FakeProcessor> watch = processor;
    rig.engine.setTrackChain({slot(std::move(processor))});
    rig.device.runBlock(128);

    rig.engine.setTrackChain({});
    CHECK(rig.engine.collectRetired() == 1);
    CHECK_FALSE(watch.expired());

    rig.device.runBlock(128);
    CHECK(rig.engine.collectRetired() == 0);
    CHECK(watch.expired());
}

TEST_CASE("The engine never allocates while processing a chain", "[realtime][chain]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::mono(0));
    rig.engine.setTrackChain({slot(std::make_shared<FakeProcessor>(1)), slot(std::make_shared<FakeProcessor>(2))});

    const gc::test::AllocationGuard guard;
    for (const std::size_t frames : blockSizes) {
        rig.device.runBlock(frames);
    }

    CHECK(guard.allocations() == 0);
}

namespace {

/// Everything queued so far, oldest first.
template <typename T>
std::vector<T> drain(rigtorp::SPSCQueue<T>& queue)
{
    std::vector<T> items;
    while (const T* item = queue.front()) {
        items.push_back(*item);
        queue.pop();
    }
    return items;
}

} // namespace

TEST_CASE("A take starts on the first block after Record and records every frame until Stop", "[engine][recording]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::mono(0));
    rig.engine.setTrackGain(0.5F);
    rig.runSettled(100); // the device is 1'124 frames in
    gc::RecordingTap tap{format.sampleRate, 1.0, 64};

    rig.engine.startRecording(tap);
    CHECK(tap.startSample == -1);
    for (const std::size_t frames : blockSizes) {
        rig.device.runBlock(frames);
    }
    rig.engine.stopRecording();
    CHECK_FALSE(rig.engine.recordingReleased()); // a block may still hold the tap
    rig.device.runBlock(128);
    CHECK(rig.engine.recordingReleased());

    CHECK(tap.startSample == settle + 100);
    const auto dry = drain(tap.dry);
    const auto processed = drain(tap.processed);
    const std::size_t recorded = 1 + 32 + 128 + 64 + 512 + 7;
    REQUIRE(dry.size() == recorded); // the block after Stop is not recorded
    REQUIRE(processed.size() == recorded);
    CHECK(std::ranges::all_of(dry, [](auto f) { return f.left == 0.5F && f.right == 0.5F; })); // before the fader
    CHECK(std::ranges::all_of(processed, [](auto f) { return f.left == 0.25F && f.right == 0.25F; }));

    const auto clock = drain(tap.clock);
    REQUIRE(clock.size() == blockSizes.size());
    CHECK(clock.front().samplePosition == tap.startSample);
    CHECK(clock[1].samplePosition == clock[0].samplePosition + 1);
    CHECK(clock.back().samplePosition == tap.startSample + static_cast<std::int64_t>(recorded - 7));
    CHECK(tap.droppedDry == 0);
    CHECK(tap.droppedProcessed == 0);
}

TEST_CASE("Frames a writer had no room for are counted, not waited for", "[engine][recording]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::mono(0));
    gc::RecordingTap tap{1'000.0, 0.1, 2}; // room for 100 frames and 2 clock points

    rig.engine.startRecording(tap);
    rig.device.runBlock(64);
    rig.device.runBlock(64);
    rig.device.runBlock(64);

    CHECK(drain(tap.dry).size() + tap.droppedDry == 192);
    CHECK(tap.droppedDry >= 92);
    CHECK(tap.droppedProcessed >= 92);
    CHECK(tap.droppedClock >= 1);
}

TEST_CASE("Without a running device a stopped take is released at once", "[engine][recording]")
{
    gc::audio::AudioEngine engine;
    gc::RecordingTap tap{48'000.0, 0.1, 8};
    engine.startRecording(tap);
    CHECK_FALSE(engine.recordingReleased());
    engine.stopRecording();
    CHECK(engine.recordingReleased());
}

TEST_CASE("The engine never allocates while recording", "[realtime][recording]")
{
    Rig rig;
    rig.engine.setTrackInput(InputSource::stereo(0, 1));
    gc::RecordingTap tap{format.sampleRate, 1.0, 64};
    rig.engine.startRecording(tap);

    const gc::test::AllocationGuard guard;
    for (const std::size_t frames : blockSizes) {
        rig.device.runBlock(frames);
    }
    rig.engine.stopRecording();
    rig.device.runBlock(64);

    CHECK(guard.allocations() == 0);
}

namespace {

/// A song whose frame n holds n + 1 on the left and its negative on the right, so every frame says where it is from.
std::unique_ptr<gc::audio::BackingAudio> numberedSong(std::size_t frames)
{
    auto song = std::make_unique<gc::audio::BackingAudio>();
    song->sampleRate = format.sampleRate;
    for (std::size_t n = 0; n < frames; ++n) {
        song->left.push_back(static_cast<float>(n + 1));
        song->right.push_back(-static_cast<float>(n + 1));
    }
    return song;
}

/// Whether `samples` count up by one from `first`.
bool countsFrom(std::span<const float> samples, float first)
{
    for (const float sample : samples) {
        if (sample != first) {
            return false;
        }
        first += 1.0F;
    }
    return true;
}

} // namespace

TEST_CASE("The song plays from the chosen frame, sample by sample, and can jump", "[engine][backing]")
{
    Rig rig;
    rig.engine.setBacking(numberedSong(10'000));
    rig.device.runBlock(64);
    CHECK(allEqual(rig.out(0, 64), 0.0F)); // loaded, not playing
    CHECK_FALSE(rig.engine.backingPosition().has_value());

    rig.engine.playBacking(100);
    rig.device.runBlock(64);
    CHECK(countsFrom(rig.out(0, 64), 101.0F)); // the first sample at full level
    CHECK(rig.out(1, 64).front() == -101.0F);
    rig.device.runBlock(7);
    CHECK(countsFrom(rig.out(0, 7), 165.0F));
    CHECK(rig.engine.backingPosition() == 171);

    rig.engine.playBacking(5'000);
    rig.device.runBlock(32);
    CHECK(countsFrom(rig.out(0, 32), 5'001.0F));
}

TEST_CASE("Stopping the song fades it out; playing again starts where it is told", "[engine][backing]")
{
    Rig rig;
    auto song = std::make_unique<gc::audio::BackingAudio>();
    song->left.assign(48'000, 1.0F);
    song->right.assign(48'000, 1.0F);
    rig.engine.setBacking(std::move(song));
    rig.engine.playBacking(0);
    rig.device.runBlock(128);
    CHECK(allEqual(rig.out(0), 1.0F));

    rig.engine.stopBacking();
    float last = 1.0F;
    bool smooth = true;
    for (int block = 0; block < 10; ++block) {
        rig.device.runBlock(128);
        for (const float sample : rig.out(0)) {
            smooth = smooth && last - sample >= 0.0F && last - sample < 0.01F;
            last = sample;
        }
    }
    CHECK(smooth);
    CHECK(last == 0.0F);
    CHECK_FALSE(rig.engine.backingPosition().has_value());

    rig.engine.playBacking(0);
    rig.device.runBlock(128);
    CHECK(allEqual(rig.out(0), 1.0F));
}

TEST_CASE("The song ends in silence, at any block size", "[engine][backing]")
{
    Rig rig;
    rig.engine.setBacking(numberedSong(100));
    rig.engine.playBacking(0);
    rig.device.runBlock(64);
    rig.device.runBlock(64);
    CHECK(countsFrom(rig.out(0, 36), 65.0F));
    CHECK(allEqual(rig.out(0, 64).subspan(36), 0.0F));
    CHECK_FALSE(rig.engine.backingPosition().has_value());
    rig.device.runBlock(64);
    CHECK(allEqual(rig.out(0, 64), 0.0F));

    rig.engine.playBacking(100); // past the end
    rig.device.runBlock(64);
    CHECK(allEqual(rig.out(0, 64), 0.0F));
    CHECK_FALSE(rig.engine.backingPosition().has_value());
}

TEST_CASE("Each track has its own chain, fader, mute and meter; the monitor hears both", "[engine][backing]")
{
    using gc::audio::TrackId;
    Rig rig;
    rig.engine.setTrackInput(InputSource::mono(0)); // 0.5
    auto song = std::make_unique<gc::audio::BackingAudio>();
    song->left.assign(48'000, 0.25F);
    song->right.assign(48'000, 0.25F);
    rig.engine.setBacking(std::move(song));
    rig.engine.setTrackChain({slot(std::make_shared<FakeProcessor>(2, 2.0F))}, TrackId::Backing);
    rig.engine.setTrackGain(0.5F, TrackId::Backing);
    rig.engine.setTrackGain(0.5F);
    rig.engine.playBacking(0);
    rig.runSettled();

    CHECK(allEqual(rig.out(0), 0.5F)); // 0.5 × 0.5 + 0.25 × 2 × 0.5
    [[maybe_unused]] const auto ramps = rig.engine.takeTrackPeaks(TrackId::Backing);
    rig.device.runBlock(128);
    CHECK(rig.engine.takeTrackPeaks(TrackId::Backing).left == 0.25F);

    rig.engine.setTrackMuted(true, TrackId::Backing);
    rig.runSettled();
    CHECK(allEqual(rig.out(0), 0.25F)); // only the instrument
}

TEST_CASE("A take starts the song in its own first block and records what was heard", "[engine][backing][recording]")
{
    using gc::audio::TrackId;
    Rig rig;
    rig.engine.setBacking(numberedSong(300));
    rig.engine.setTrackGain(0.5F, TrackId::Backing);
    rig.runSettled(100);
    rig.engine.playBacking(7); // rehearsing when Record is pressed
    rig.device.runBlock(64);

    gc::RecordingTap tap{format.sampleRate, 1.0, 64, 50};
    REQUIRE(tap.backing.has_value());
    rig.engine.startRecording(tap);
    for (int block = 0; block < 4; ++block) {
        rig.device.runBlock(64);
    }
    rig.engine.stopRecording();
    rig.device.runBlock(64);

    const auto backing = drain(tap.backing->queue);
    REQUIRE(backing.size() == 256); // as long as the instrument, also after the song is over
    CHECK(drain(tap.processed).size() == 256);
    CHECK(backing.front().left == 25.5F); // frame 50 of the song at the take's first sample
    CHECK(backing[249].left == 150.0F);   // its last one
    CHECK(backing[250].left == 0.0F);
    CHECK(tap.backing->dropped == 0);
}

TEST_CASE("A replaced song is freed on the main thread once the audio thread has left it", "[engine][backing]")
{
    Rig rig;
    rig.engine.setBacking(numberedSong(1'000));
    rig.engine.playBacking(0);
    rig.device.runBlock(64);
    rig.engine.setBacking(nullptr);
    CHECK(rig.engine.collectRetired() == 1);
    rig.device.runBlock(64);
    CHECK(rig.engine.collectRetired() == 0);
    CHECK(allEqual(rig.out(0, 64), 0.0F));
    CHECK_FALSE(rig.engine.backingPosition().has_value());
}

TEST_CASE("The engine never allocates while the song plays and is recorded", "[realtime][backing]")
{
    Rig rig;
    rig.engine.setBacking(numberedSong(1'000));
    gc::RecordingTap tap{format.sampleRate, 1.0, 64, 0};

    const gc::test::AllocationGuard guard;
    rig.engine.playBacking(0);
    rig.device.runBlock(64);
    rig.engine.startRecording(tap);
    for (const std::size_t frames : blockSizes) {
        rig.device.runBlock(frames);
    }
    rig.engine.stopRecording();
    rig.engine.stopBacking();
    rig.device.runBlock(512); // through the end of the song
    rig.device.runBlock(512);

    CHECK(guard.allocations() == 0);
}
