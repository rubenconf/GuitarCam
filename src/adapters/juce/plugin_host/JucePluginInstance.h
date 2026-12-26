// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/plugins/Layout.h"
#include "core/plugins/ports/PluginInstance.h"

#include <juce_audio_processors_headless/juce_audio_processors_headless.h>

#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace gc::adapters {

/// `PluginInstance` over a JUCE-hosted plugin (VST3 in the app; any `AudioPluginInstance` in tests).
/// Created on the main thread with the first layout of `plugins::preferredLayouts()` the plugin accepts.
class JucePluginInstance final : public plugins::PluginInstance {
public:
    /// Chooses the layout (only the main buses stay enabled). Unimplemented when the plugin takes none of them.
    [[nodiscard]] static Expected<std::unique_ptr<JucePluginInstance>> create(
        std::unique_ptr<::juce::AudioPluginInstance> plugin, plugins::PluginDescription description);

    JucePluginInstance(const JucePluginInstance&) = delete;
    JucePluginInstance& operator=(const JucePluginInstance&) = delete;
    JucePluginInstance(JucePluginInstance&&) = delete;
    JucePluginInstance& operator=(JucePluginInstance&&) = delete;
    ~JucePluginInstance() override;

    [[nodiscard]] std::size_t channels() const noexcept override;
    void prepare(double sampleRate, std::size_t maxFrames) override;
    void process(std::span<float* const> channels, std::size_t frames) noexcept override;
    void release() override;

    [[nodiscard]] const plugins::PluginDescription& description() const noexcept override;
    [[nodiscard]] std::size_t latencyFrames() const override;
    [[nodiscard]] std::vector<std::byte> state() override;
    void restoreState(std::span<const std::byte> state) override;
    [[nodiscard]] bool hasEditor() const override;

    [[nodiscard]] plugins::Layout layout() const noexcept { return layout_; }
    /// For the editor window (main thread).
    [[nodiscard]] ::juce::AudioPluginInstance& plugin() noexcept { return *plugin_; }
    [[nodiscard]] const ::juce::AudioPluginInstance& plugin() const noexcept { return *plugin_; }

private:
    JucePluginInstance(std::unique_ptr<::juce::AudioPluginInstance> plugin, plugins::PluginDescription description,
        plugins::Layout layout);

    std::unique_ptr<::juce::AudioPluginInstance> plugin_;
    plugins::PluginDescription description_;
    plugins::Layout layout_;
    ::juce::MidiBuffer midi_; // always empty; reserved in prepare
    bool prepared_{false};    // main thread
};

} // namespace gc::adapters
