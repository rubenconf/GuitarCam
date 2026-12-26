// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <filesystem>

namespace gc::adapters {

/// The take's time: "0:07", "12:34", "1:02:03".
[[nodiscard]] ::juce::String describeElapsed(double seconds);

/// The line next to the time while recording: how long the disk lasts, and what was lost, if anything.
struct RecordingHealth {
    ::juce::String text;
    bool problem{false};
};
[[nodiscard]] RecordingHealth describeHealth(const application::RecordingState& recording);

/// What to say when Record gives a take without the instrument, because it has no input; empty when it has one.
[[nodiscard]] ::juce::String describeSilentTake(const application::AppState& state);

/// Heading and explanation of a take that did not start, ended early or was not finalized.
struct RecordingProblemText {
    ::juce::String heading;
    ::juce::String message;
};
[[nodiscard]] RecordingProblemText describeRecordingProblem(const application::RecordingProblem& problem);

/// A path as the UI shows it and as JUCE takes it.
[[nodiscard]] ::juce::String pathText(const std::filesystem::path& path);

/// A take folder by its name ("2026-12-24_20-05-09").
[[nodiscard]] ::juce::String takeName(const std::filesystem::path& folder);

/// Why a control is disabled while a take records.
[[nodiscard]] ::juce::String lockedTooltip();

/// Enables `control` unless a take records; its tooltip is `tooltip`, or why it is disabled.
template <typename Control>
void lockWhileRecording(Control& control, const application::AppState& state, const ::juce::String& tooltip)
{
    const bool locked = state.recording.structureLocked();
    control.setEnabled(!locked);
    control.setTooltip(locked ? lockedTooltip() : tooltip);
}

} // namespace gc::adapters
