// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/AudioStatusText.h"

#include <catch2/catch_test_macros.hpp>

#include <optional>

using gc::application::AudioDeviceStatus;
using gc::application::AudioState;

namespace {

AudioState running(double sampleRate, std::size_t buffer, gc::audio::DeviceTelemetry telemetry = {})
{
    return AudioState{.status = AudioDeviceStatus::Running,
        .setup = gc::audio::DeviceSetup{.driver = "ASIO",
            .device = "Caf\xc3\xa9 Interface",
            .sampleRate = sampleRate,
            .bufferFrames = buffer,
            .inputNames = {},
            .outputNames = {},
            .inputLatencyFrames = 154,
            .outputLatencyFrames = 166},
        .deviceName = {},
        .telemetry = telemetry};
}

AudioState problem(AudioDeviceStatus status)
{
    return AudioState{.status = status, .setup = std::nullopt, .deviceName = "Focusrite", .telemetry = {}};
}

} // namespace

TEST_CASE("The device line shows driver, device, rate and buffer with its duration", "[juce_ui]")
{
    CHECK(gc::adapters::describeDevice(running(48'000.0, 128)) ==
        juce::String::fromUTF8(
            "Audio: ASIO \xc2\xb7 Caf\xc3\xa9 Interface \xc2\xb7 48 kHz \xc2\xb7 128 samples (2.7 ms)"));
    CHECK(gc::adapters::describeDevice(running(44'100.0, 64)) ==
        juce::String::fromUTF8(
            "Audio: ASIO \xc2\xb7 Caf\xc3\xa9 Interface \xc2\xb7 44.1 kHz \xc2\xb7 64 samples (1.5 ms)"));
}

TEST_CASE("The device line says audio is off when no device runs", "[juce_ui]")
{
    CHECK(gc::adapters::describeDevice(AudioState{}) == "Audio is off");
}

TEST_CASE("Device problems name the device and say what to do", "[juce_ui]")
{
    const auto unavailableText = gc::adapters::describeProblem(problem(AudioDeviceStatus::Unavailable));
    const auto lostText = gc::adapters::describeProblem(problem(AudioDeviceStatus::Lost));

    CHECK(unavailableText.heading.isNotEmpty());
    CHECK(unavailableText.message.contains("\"Focusrite\""));
    CHECK(unavailableText.message.contains("Retry"));
    CHECK(lostText.message.contains("\"Focusrite\""));
    CHECK(lostText.heading != unavailableText.heading);
    CHECK(gc::adapters::describeProblem(running(48'000.0, 128)).heading.isEmpty());
}

TEST_CASE("The reset notice names the backup files", "[juce_ui]")
{
    gc::application::AppState reset;
    reset.resetDocuments = {"settings.xml.bak-1", "session.xml.bak-1"};
    gc::application::AppState unmovable;
    unmovable.resetDocuments = {""};

    CHECK(gc::adapters::describeReset(reset).contains("\"settings.xml.bak-1\", \"session.xml.bak-1\""));
    CHECK(gc::adapters::describeReset(unmovable).isNotEmpty());
    CHECK_FALSE(gc::adapters::describeReset(unmovable).contains("kept"));
    CHECK(gc::adapters::describeReset(gc::application::AppState{}).isEmpty());
}

TEST_CASE("The status bar shows round-trip latency, CPU load and dropouts", "[juce_ui]")
{
    CHECK(gc::adapters::describeTelemetry(running(48'000.0, 128, {.cpuLoad = 0.123, .xruns = 2})) ==
        "Latency 6.7 ms   CPU 12 %   Dropouts 2");
    CHECK(gc::adapters::describeTelemetry(running(48'000.0, 128, {.cpuLoad = 0.0, .xruns = -1})) ==
        "Latency 6.7 ms   CPU 0 %");
    CHECK(gc::adapters::describeTelemetry(AudioState{}).isEmpty());
}
