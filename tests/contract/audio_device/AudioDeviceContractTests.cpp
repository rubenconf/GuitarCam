// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The AudioDevice contract (core/audio/ports/AudioDevice.h), run against the fake and every adapter.
// To add an adapter: write a fixture with device() and missingDeviceState(), and add it to the lists.
//
// Cases that need a real audio device are hidden ([.hardware]): CI machines have none. Run them on a machine
// with audio:  contract_audio_device_tests "[hardware]"

#include "adapters/juce/audio_device/JuceAudioDevice.h"
#include "support/FakeAudioDevice.h"

#include <juce_events/juce_events.h>

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <string>
#include <thread>

namespace {

constexpr const char* missingDevice = "GuitarCam test device that does not exist";

class FakeFixture {
public:
    gc::audio::AudioDevice& device() { return device_; }
    std::string missingDeviceState()
    {
        device_.failNextOpen(
            gc::Error{.code = gc::ErrorCode::Unavailable, .message = "missing", .context = missingDevice});
        return std::string{"<DEVICESETUP audioOutputDeviceName=\""} + missingDevice + "\"/>";
    }
    /// The fake runs a block only when asked.
    void letTheDeviceRun() { device_.runBlock(64); }

private:
    gc::test::FakeAudioDevice device_{gc::audio::DeviceFormat{
        .sampleRate = 48'000.0, .maxBlockFrames = 128, .inputChannels = 2, .outputChannels = 2}};
};

class JuceFixture {
public:
    gc::audio::AudioDevice& device() { return device_; }
    static std::string missingDeviceState()
    {
        return std::string{"<DEVICESETUP audioOutputDeviceName=\""} + missingDevice + "\" audioInputDeviceName=\"" +
            missingDevice + "\"/>";
    }
    static void letTheDeviceRun() { std::this_thread::sleep_for(std::chrono::milliseconds{500}); }

private:
    juce::ScopedJuceInitialiser_GUI gui_; // AudioDeviceManager posts change messages
    gc::adapters::JuceAudioDevice device_;
};

/// Counts the calls the device makes; `process` may run on another thread.
class CountingCallback final : public gc::audio::AudioCallback {
public:
    void prepare(const gc::audio::DeviceFormat& format) override
    {
        ++prepared;
        prepared_format = format;
    }
    void process(const gc::audio::AudioIo& io) noexcept override
    {
        if (io.frames <= prepared_format.maxBlockFrames) {
            processed.fetch_add(1, std::memory_order_relaxed);
        } else {
            oversized.fetch_add(1, std::memory_order_relaxed);
        }
    }
    void release() override { ++released; }

    int prepared{0};
    int released{0};
    gc::audio::DeviceFormat prepared_format{};
    std::atomic<int> processed{0};
    std::atomic<int> oversized{0};
};

} // namespace

TEMPLATE_TEST_CASE("AudioDevice reports a missing device as Unavailable, naming it", "[contract][audio_device]",
    FakeFixture, JuceFixture)
{
    TestType fixture;
    CountingCallback callback;

    const auto opened = fixture.device().open(fixture.missingDeviceState(), callback);

    REQUIRE_FALSE(opened.has_value());
    CHECK(opened.error().code == gc::ErrorCode::Unavailable);
    CHECK(opened.error().context == missingDevice);
    CHECK_FALSE(fixture.device().setup().has_value());
    CHECK(callback.prepared == 0);
}

TEMPLATE_TEST_CASE("AudioDevice has no setup before it is opened", "[contract][audio_device]", FakeFixture, JuceFixture)
{
    TestType fixture;

    fixture.device().close();

    CHECK_FALSE(fixture.device().setup().has_value());
    CHECK(fixture.device().telemetry().cpuLoad == 0.0);
}

TEMPLATE_TEST_CASE("AudioDevice opens the default device and drives the callback",
    "[contract][audio_device][.hardware]", FakeFixture, JuceFixture)
{
    TestType fixture;
    CountingCallback callback;

    REQUIRE(fixture.device().open("", callback).has_value());
    fixture.letTheDeviceRun();
    const auto setup = fixture.device().setup();
    fixture.device().close();

    REQUIRE(setup.has_value());
    CHECK(setup.value_or(gc::audio::DeviceSetup{}).sampleRate > 0.0);
    CHECK(callback.prepared == 1);
    CHECK(callback.processed.load() > 0);
    CHECK(callback.oversized.load() == 0);
    CHECK(callback.released == 1);
    CHECK_FALSE(fixture.device().setup().has_value());
}
