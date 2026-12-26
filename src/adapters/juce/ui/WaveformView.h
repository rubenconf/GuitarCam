// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <vector>

namespace gc::adapters {

/// The song's level over its length, and on it the playhead and what plays now. It is a slider in seconds: click or
/// drag to move the playhead (reported when the mouse is released), arrow keys 1 s, Page Up/Down 10 s, Home the start.
class WaveformView final : public ::juce::Slider {
public:
    WaveformView();

    /// `position`: what plays now; the playhead while stopped.
    void show(std::shared_ptr<const std::vector<float>> waveform, double duration, double playhead, double position);

    void paint(::juce::Graphics& g) override;
    bool keyPressed(const ::juce::KeyPress& key) override;
    [[nodiscard]] ::juce::String getTextFromValue(double value) override;

private:
    [[nodiscard]] int xOf(double seconds) const;

    std::shared_ptr<const std::vector<float>> waveform_;
    double position_{0.0};
};

} // namespace gc::adapters
