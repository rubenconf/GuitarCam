// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/MeterBallistics.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::adapters {

/// Stereo level meter (two horizontal bars, peak-hold marks, "CLIP" in text as well as colour).
/// Screen readers read the level of the louder side in dB.
class LevelMeter final : public ::juce::Component {
public:
    LevelMeter();

    void setReadings(const application::MeterReading& left, const application::MeterReading& right);

    void paint(::juce::Graphics& g) override;
    std::unique_ptr<::juce::AccessibilityHandler> createAccessibilityHandler() override;

    [[nodiscard]] ::juce::String levelText() const;

private:
    application::MeterReading left_;
    application::MeterReading right_;
};

} // namespace gc::adapters
