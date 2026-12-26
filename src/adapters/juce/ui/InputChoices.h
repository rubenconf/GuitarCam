// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/AudioEngine.h"
#include "core/audio/InputSource.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <string>
#include <vector>

namespace gc::adapters {

/// A choice in a selector: what it shows and what it selects.
template <typename Value>
struct Choice {
    ::juce::String label;
    Value value;
};

/// Inputs a track can listen to: none, every input alone, and neighbouring pairs (1+2, 3+4, ...) in stereo.
[[nodiscard]] std::vector<Choice<audio::InputSource>> inputChoices(const std::vector<std::string>& inputNames);

/// Output pairs the monitor can play on: 1+2, 3+4, ...; a device with one output plays on it alone.
[[nodiscard]] std::vector<Choice<audio::OutputPair>> outputChoices(const std::vector<std::string>& outputNames);

} // namespace gc::adapters
