// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/plugin_host/JucePluginInstance.h"

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

namespace gc::adapters {

namespace {

::juce::AudioChannelSet channelSet(std::size_t channels)
{
    return channels == 1 ? ::juce::AudioChannelSet::mono() : ::juce::AudioChannelSet::stereo();
}

/// Main buses only: sidechains and auxiliary buses are switched off.
std::optional<plugins::Layout> chooseLayout(::juce::AudioPluginInstance& plugin)
{
    if (plugin.getBusCount(true) == 0 || plugin.getBusCount(false) == 0) {
        return std::nullopt; // an instrument or an analyser: not an effect for a track
    }
    for (const auto layout : plugins::preferredLayouts()) {
        auto buses = plugin.getBusesLayout();
        std::ranges::fill(buses.inputBuses, ::juce::AudioChannelSet::disabled());
        std::ranges::fill(buses.outputBuses, ::juce::AudioChannelSet::disabled());
        buses.inputBuses.getReference(0) = channelSet(layout.inputs);
        buses.outputBuses.getReference(0) = channelSet(layout.outputs);
        if (plugin.setBusesLayout(buses)) {
            return layout;
        }
    }
    return std::nullopt;
}

} // namespace

Expected<std::unique_ptr<JucePluginInstance>> JucePluginInstance::create(
    std::unique_ptr<::juce::AudioPluginInstance> plugin, plugins::PluginDescription description)
{
    const auto layout = chooseLayout(*plugin);
    if (!layout) {
        return std::unexpected(Error{.code = ErrorCode::Unimplemented,
            .message = "The plugin accepts no mono or stereo effect layout",
            .context = description.name});
    }
    return std::unique_ptr<JucePluginInstance>{
        new JucePluginInstance{std::move(plugin), std::move(description), *layout}};
}

JucePluginInstance::JucePluginInstance(
    std::unique_ptr<::juce::AudioPluginInstance> plugin, plugins::PluginDescription description, plugins::Layout layout)
    : plugin_{std::move(plugin)}
    , description_{std::move(description)}
    , layout_{layout}
{}

JucePluginInstance::~JucePluginInstance()
{
    if (prepared_) {
        plugin_->releaseResources();
    }
}

std::size_t JucePluginInstance::channels() const noexcept
{
    return plugins::processingChannels(layout_);
}

void JucePluginInstance::prepare(double sampleRate, std::size_t maxFrames)
{
    const auto frames = static_cast<int>(maxFrames);
    plugin_->setRateAndBufferSizeDetails(sampleRate, frames);
    plugin_->prepareToPlay(sampleRate, frames);
    midi_.ensureSize(256);
    prepared_ = true;
}

void JucePluginInstance::process(std::span<float* const> channels, std::size_t frames) noexcept
{
    const auto count = std::min(channels.size(), plugins::processingChannels(layout_));
    if (layout_.inputs == 1 && count == 2) {
        // Mono in, stereo out: the plugin reads the first channel only, so it gets both sides mixed.
        const std::span left{channels[0], frames};
        const std::span right{channels[1], frames};
        std::ranges::transform(left, right, left.begin(), [](float l, float r) { return 0.5F * (l + r); });
    }
    ::juce::AudioBuffer<float> buffer{channels.data(), static_cast<int>(count), static_cast<int>(frames)};
    midi_.clear();
    plugin_->processBlock(buffer, midi_);
    if (layout_.outputs == 1 && count == 2) {
        std::copy_n(channels[0], frames, channels[1]); // stereo in, mono out: heard on both sides
    }
}

void JucePluginInstance::release()
{
    if (prepared_) {
        plugin_->releaseResources();
        prepared_ = false;
    }
}

const plugins::PluginDescription& JucePluginInstance::description() const noexcept
{
    return description_;
}

std::size_t JucePluginInstance::latencyFrames() const
{
    return static_cast<std::size_t>(std::max(0, plugin_->getLatencySamples()));
}

std::vector<std::byte> JucePluginInstance::state()
{
    ::juce::MemoryBlock block;
    plugin_->getStateInformation(block);
    const auto* const first = static_cast<const std::byte*>(block.getData());
    return {first, first + block.getSize()}; // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
}

void JucePluginInstance::restoreState(std::span<const std::byte> state)
{
    plugin_->setStateInformation(state.data(), static_cast<int>(state.size()));
}

bool JucePluginInstance::hasEditor() const
{
    return plugin_->hasEditor();
}

} // namespace gc::adapters
