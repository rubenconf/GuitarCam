// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "adapters/juce/ui/GainSlider.h"
#include "adapters/juce/ui/InputChoices.h"
#include "adapters/juce/ui/LevelMeter.h"
#include "core/application/AppState.h"
#include "core/application/ports/AppActions.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <string>
#include <vector>

namespace gc::adapters {

/// The instrument track: input, volume, mute and level.
class TrackStrip final : public ::juce::Component {
public:
    explicit TrackStrip(application::AppActions& actions);

    void show(const application::AppState& state);

    void paint(::juce::Graphics& g) override;
    void resized() override;

private:
    application::AppActions& actions_;
    ::juce::Label heading_;
    ::juce::Label inputLabel_;
    ::juce::ComboBox input_;
    ::juce::Label gainLabel_;
    GainSlider gain_;
    ::juce::TextButton mute_;
    LevelMeter meter_;
    std::vector<std::string> inputNames_;
    std::vector<Choice<audio::InputSource>> choices_;
};

/// What the player hears: the output pair, the monitor volume and the audio device settings.
class MonitorStrip final : public ::juce::Component {
public:
    explicit MonitorStrip(application::AppActions& actions);

    void show(const application::AppState& state);

    void paint(::juce::Graphics& g) override;
    void resized() override;

private:
    application::AppActions& actions_;
    ::juce::Label heading_;
    ::juce::Label outputsLabel_;
    ::juce::ComboBox outputs_;
    ::juce::Label gainLabel_;
    GainSlider gain_;
    ::juce::TextButton settings_;
    std::vector<std::string> outputNames_;
    std::vector<Choice<audio::OutputPair>> choices_;
};

} // namespace gc::adapters
