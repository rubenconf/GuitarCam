// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"
#include "core/application/ports/AppActions.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <filesystem>
#include <functional>
#include <optional>

namespace gc::adapters {

/// Recording at a glance: the Record/Stop button and the countdown before a take, the take's time, its health, the
/// progress of the final file and where the last take was saved.
class RecordingPanel final : public ::juce::Component {
public:
    /// `onSettings` opens the settings window.
    RecordingPanel(application::AppActions& actions, std::function<void()> onSettings);

    void show(const application::AppState& state);
    void paint(::juce::Graphics& g) override;
    void resized() override;

private:
    void showRecordButton(const application::AppState& state);
    void showCountdown(const application::AppState& state);
    [[nodiscard]] ::juce::String statusText(const application::RecordingState& recording) const;
    void announce(const application::RecordingState& recording);

    ::juce::TextButton record_;
    ::juce::ComboBox countdown_;
    ::juce::Label time_;
    ::juce::Label status_;
    double progress_{0.0}; // read by `progressBar_`: declared before it
    ::juce::ProgressBar progressBar_{progress_};
    ::juce::TextButton cancel_;
    ::juce::TextButton openFolder_;
    ::juce::TextButton settings_;
    std::optional<std::filesystem::path> savedTake_;
    std::optional<std::filesystem::path> announcedTake_; // the last "Take saved" told to a screen reader
    bool countsDown_{false};
    audio::TransportState shown_{audio::TransportState::Stopped};
};

} // namespace gc::adapters
