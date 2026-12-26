// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "adapters/juce/ui/GainSlider.h"
#include "adapters/juce/ui/LevelMeter.h"
#include "adapters/juce/ui/WaveformView.h"
#include "core/application/AppState.h"
#include "core/application/ports/AppActions.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace gc::adapters {

/// The backing track over the full width: the song, where it starts, playback, volume, mute and level. Without a
/// song it is one line that offers to choose one, so the camera keeps the height.
class BackingStrip final : public ::juce::Component {
public:
    explicit BackingStrip(application::AppActions& actions);

    void show(const application::AppState& state);
    [[nodiscard]] int preferredHeight() const;
    /// What "⋯" offers; for tests.
    [[nodiscard]] const ::juce::PopupMenu& menu() const noexcept { return menu_; }

    void paint(::juce::Graphics& g) override;
    void resized() override;

private:
    void chooseFile();

    application::AppActions& actions_;
    ::juce::Label name_;
    ::juce::Label message_; ///< in the waveform's place: no song, loading or what is wrong
    ::juce::TextButton choose_;
    ::juce::TextButton play_;
    ::juce::Label time_;
    ::juce::TextButton more_;
    ::juce::PopupMenu menu_;
    WaveformView waveform_;
    GainSlider gain_;
    ::juce::TextButton mute_;
    LevelMeter meter_;
    std::unique_ptr<::juce::FileChooser> chooser_;
    application::BackingStatus shown_{application::BackingStatus::None};
};

} // namespace gc::adapters
