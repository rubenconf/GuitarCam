// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstddef>

namespace gc::adapters {

/// One line describing the open device, e.g. "Audio: ASIO · Focusrite USB · 48 kHz · 128 samples (2.7 ms)".
[[nodiscard]] ::juce::String describeDevice(const application::AudioState& audio);

/// Heading and explanation for a device problem; both empty when there is none.
struct AudioProblemText {
    ::juce::String heading;
    ::juce::String message;
};
[[nodiscard]] AudioProblemText describeProblem(const application::AudioState& audio);

/// The notice shown when stored settings or session could not be used; empty when there is none.
[[nodiscard]] ::juce::String describeReset(const application::AppState& state);

/// Status bar text: round-trip latency (with what the plugins add), CPU load and dropouts of the running device;
/// empty when none runs.
[[nodiscard]] ::juce::String describeTelemetry(
    const application::AudioState& audio, std::size_t pluginLatencyFrames = 0);

} // namespace gc::adapters
