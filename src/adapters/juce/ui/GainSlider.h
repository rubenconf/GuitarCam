// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/Decibels.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::adapters {

/// Horizontal fader in dB from "-inf" to +6 dB. Arrow keys move 1 dB, with Shift 0.1 dB; double-click resets to 0 dB.
class GainSlider final : public ::juce::Slider {
public:
    static constexpr double minimumDb = audio::silenceDb; ///< shown and applied as -inf
    static constexpr double maximumDb = 6.0;

    explicit GainSlider(const ::juce::String& title);

    bool keyPressed(const ::juce::KeyPress& key) override;
    [[nodiscard]] double getValueFromText(const ::juce::String& text) override;
    [[nodiscard]] ::juce::String getTextFromValue(double value) override;
};

} // namespace gc::adapters
