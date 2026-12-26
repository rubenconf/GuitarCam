// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/AudioStatusText.h"

#include <string>

namespace gc::adapters {

namespace {

::juce::String fromUtf8(const std::string& text)
{
    return ::juce::String::fromUTF8(text.data(), static_cast<int>(text.size()));
}

} // namespace

::juce::String describeDevice(const application::AudioState& audio)
{
    if (audio.status != application::AudioDeviceStatus::Running || !audio.setup) {
        return TRANS("Audio is off");
    }
    const auto& setup = *audio.setup;
    const auto kHz = ::juce::String{setup.sampleRate / 1000.0, setup.sampleRate == 44'100.0 ? 1 : 0};
    const auto ms = ::juce::String{static_cast<double>(setup.bufferFrames) * 1000.0 / setup.sampleRate, 1};
    // JUCE reads a plain `const char*` as ASCII: text with other characters goes through CharPointer_UTF8.
    return TRANS(::juce::CharPointer_UTF8{
                     "Audio: {driver} \xc2\xb7 {device} \xc2\xb7 {rate} kHz \xc2\xb7 {buffer} samples ({ms} ms)"})
        .replace("{driver}", fromUtf8(setup.driver))
        .replace("{device}", fromUtf8(setup.device))
        .replace("{rate}", kHz)
        .replace("{buffer}", ::juce::String{setup.bufferFrames})
        .replace("{ms}", ms);
}

AudioProblemText describeProblem(const application::AudioState& audio)
{
    const auto device = fromUtf8(audio.deviceName);
    switch (audio.status) {
    case application::AudioDeviceStatus::Unavailable:
        return {.heading = TRANS("The audio device could not be opened"),
            .message = TRANS("\"{device}\" may be unplugged, or another program (such as a DAW) may be using it. "
                             "Connect it or close the other program, then choose Retry. You can also pick another "
                             "device in Audio settings.")
                .replace("{device}", device)};
    case application::AudioDeviceStatus::Lost:
        return {.heading = TRANS("The audio device stopped"),
            .message = TRANS("\"{device}\" stopped working, so audio is off. Reconnect it, then choose Retry. You can "
                             "also pick another device in Audio settings.")
                .replace("{device}", device)};
    case application::AudioDeviceStatus::NoDevice:
        return {
            .heading = TRANS("No audio device"), .message = TRANS("Choose your audio interface in Audio settings.")};
    case application::AudioDeviceStatus::Running: break;
    }
    return {};
}

::juce::String describeReset(const application::AppState& state)
{
    if (state.resetDocuments.empty()) {
        return {};
    }
    ::juce::StringArray kept;
    for (const auto& backup : state.resetDocuments) {
        if (!backup.empty()) {
            kept.add("\"" + fromUtf8(backup) + "\"");
        }
    }
    if (kept.isEmpty()) {
        return TRANS("Your saved settings could not be read, so the defaults are used.");
    }
    return TRANS("Your saved settings could not be read, so the defaults are used. The old files were kept as {files}.")
        .replace("{files}", kept.joinIntoString(", "));
}

::juce::String describeTelemetry(const application::AudioState& audio, std::size_t pluginLatencyFrames)
{
    if (audio.status != application::AudioDeviceStatus::Running || !audio.setup) {
        return {};
    }
    const auto& setup = *audio.setup;
    const auto ms = [&setup](std::size_t frames) { return static_cast<double>(frames) * 1000.0 / setup.sampleRate; };
    const double roundTripMs = ms(setup.inputLatencyFrames + setup.outputLatencyFrames + pluginLatencyFrames);
    auto text = TRANS("Latency {latency} ms").replace("{latency}", ::juce::String{roundTripMs, 1});
    if (pluginLatencyFrames > 0) {
        text += TRANS(" (plugins {latency} ms)").replace("{latency}", ::juce::String{ms(pluginLatencyFrames), 1});
    }
    text +=
        TRANS("   CPU {cpu} %").replace("{cpu}", ::juce::String{::juce::roundToInt(audio.telemetry.cpuLoad * 100.0)});
    if (audio.telemetry.xruns >= 0) {
        text += TRANS("   Dropouts {count}").replace("{count}", ::juce::String{audio.telemetry.xruns});
    }
    return text;
}

} // namespace gc::adapters
