// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/plugins/Layout.h"

#include <juce_audio_processors_headless/juce_audio_processors_headless.h>

#include <algorithm>
#include <cstring>
#include <functional>
#include <utility>
#include <vector>

namespace gc::test {

/// An in-process JUCE plugin for adapter tests: accepts the given main-bus layouts (the first is its default; a
/// sidechain input may be switched off), halves what it plays, reports 64 frames of latency once prepared, and keeps
/// a float as state.
class TestJucePlugin final : public juce::AudioPluginInstance {
public:
    explicit TestJucePlugin(std::vector<plugins::Layout> accepted, bool withSidechain = false, bool effect = true)
        : AudioPluginInstance{properties(accepted.front(), withSidechain, effect)}
        , accepted_{std::move(accepted)}
    {}

    const juce::String getName() const override { return "Test Plugin"; }
    void fillInPluginDescription(juce::PluginDescription& description) const override
    {
        description.name = getName();
        description.pluginFormatName = "Test";
        description.manufacturerName = "GuitarCam tests";
    }

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override
    {
        if (layouts.inputBuses.size() > 1 && !layouts.inputBuses[1].isDisabled()) {
            return true; // the sidechain may be on or off; only the main buses are checked below
        }
        const plugins::Layout main{.inputs = static_cast<std::size_t>(layouts.getMainInputChannels()),
            .outputs = static_cast<std::size_t>(layouts.getMainOutputChannels())};
        return std::ranges::contains(accepted_, main);
    }

    void prepareToPlay(double /*sampleRate*/, int /*maximumExpectedSamplesPerBlock*/) override
    {
        setLatencySamples(64);
        ++prepares_;
    }
    void releaseResources() override { ++releases_; }
    void processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& /*midi*/) override { buffer.applyGain(0.5F); }
    using AudioPluginInstance::processBlock;

    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return editor_ ? editor_(*this) : nullptr; }
    bool hasEditor() const override { return static_cast<bool>(editor_); }
    /// Gives the plugin an editor (the factory returns a new one, owned by the caller of `createEditor`).
    void setEditor(std::function<juce::AudioProcessorEditor*(juce::AudioProcessor&)> factory)
    {
        editor_ = std::move(factory);
    }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int /*index*/) override {}
    const juce::String getProgramName(int /*index*/) override { return {}; }
    void changeProgramName(int /*index*/, const juce::String& /*name*/) override {}

    void getStateInformation(juce::MemoryBlock& destination) override
    {
        destination.replaceAll(&value_, sizeof(value_));
    }
    void setStateInformation(const void* data, int size) override
    {
        if (std::cmp_equal(size, sizeof(value_))) {
            std::memcpy(&value_, data, sizeof(value_));
        }
    }

    [[nodiscard]] int prepares() const { return prepares_; }
    [[nodiscard]] int releases() const { return releases_; }

private:
    static BusesProperties properties(plugins::Layout main, bool withSidechain, bool effect)
    {
        const auto set = [](std::size_t channels) {
            return juce::AudioChannelSet::canonicalChannelSet(static_cast<int>(channels));
        };
        BusesProperties buses;
        if (effect) {
            buses = buses.withInput("Input", set(main.inputs), true);
        }
        buses = buses.withOutput("Output", set(main.outputs), true);
        if (withSidechain) {
            buses = buses.withInput("Sidechain", juce::AudioChannelSet::stereo(), true);
        }
        return buses;
    }

    std::vector<plugins::Layout> accepted_;
    float value_{0.25F};
    int prepares_{0};
    int releases_{0};
    std::function<juce::AudioProcessorEditor*(juce::AudioProcessor&)> editor_;
};

} // namespace gc::test
