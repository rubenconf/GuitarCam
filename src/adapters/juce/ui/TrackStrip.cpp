// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/TrackStrip.h"

#include "adapters/juce/ui/RecordingText.h"
#include "adapters/juce/ui/Theme.h"

#include <algorithm>

namespace gc::adapters {

namespace {

void styleHeading(::juce::Label& label, const ::juce::String& text)
{
    label.setText(text, ::juce::dontSendNotification);
    label.setFont(::juce::Font{theme::labelFont()});
    label.setColour(::juce::Label::textColourId, theme::textPrimary);
}

void styleFieldLabel(::juce::Label& label, const ::juce::String& text, ::juce::Component& field)
{
    label.setText(text, ::juce::dontSendNotification);
    label.setFont(::juce::Font{theme::bodyFont()});
    label.setColour(::juce::Label::textColourId, theme::textSecondary);
    label.attachToComponent(&field, false);
    field.setTitle(text);
}

void paintPanel(::juce::Graphics& g, ::juce::Rectangle<int> bounds)
{
    g.setColour(theme::surfaceRaised.withAlpha(0.5F));
    g.fillRoundedRectangle(bounds.toFloat(), theme::radiusPanel);
}

/// Fills `box` with `choices` (ids from 1) and selects `selected`, without notifying.
template <typename Value>
void fill(::juce::ComboBox& box, const std::vector<Choice<Value>>& choices, const Value& selected)
{
    box.clear(::juce::dontSendNotification);
    for (std::size_t i = 0; i < choices.size(); ++i) {
        box.addItem(choices[i].label, static_cast<int>(i) + 1);
    }
    const auto found = std::ranges::find(choices, selected, &Choice<Value>::value);
    box.setSelectedId(
        found == choices.end() ? 0 : static_cast<int>(found - choices.begin()) + 1, ::juce::dontSendNotification);
}

template <typename Value>
void select(::juce::ComboBox& box, const std::vector<Choice<Value>>& choices, const Value& selected)
{
    const auto found = std::ranges::find(choices, selected, &Choice<Value>::value);
    const int id = found == choices.end() ? 0 : static_cast<int>(found - choices.begin()) + 1;
    if (box.getSelectedId() != id) {
        box.setSelectedId(id, ::juce::dontSendNotification);
    }
}

void setGain(GainSlider& slider, float db)
{
    if (!slider.isMouseButtonDown() && slider.getValue() != static_cast<double>(db)) {
        slider.setValue(db, ::juce::dontSendNotification);
    }
}

} // namespace

TrackStrip::TrackStrip(application::AppActions& actions)
    : actions_(actions)
    , gain_(TRANS("Instrument volume"))
{
    setTitle(TRANS("Instrument"));
    setFocusContainerType(::juce::Component::FocusContainerType::focusContainer);
    styleHeading(heading_, TRANS("Instrument"));
    addAndMakeVisible(heading_);

    styleFieldLabel(inputLabel_, TRANS("Input"), input_);
    input_.setTextWhenNothingSelected(TRANS("Choose an input"));
    input_.onChange = [this] {
        const int index = input_.getSelectedId() - 1;
        if (index >= 0 && static_cast<std::size_t>(index) < choices_.size()) {
            actions_.selectTrackInput(choices_[static_cast<std::size_t>(index)].value);
        }
    };
    addAndMakeVisible(input_);

    styleFieldLabel(gainLabel_, TRANS("Volume"), gain_);
    gain_.setTooltip(TRANS("Instrument volume (arrow keys: 1 dB, with Shift: 0.1 dB; double-click: 0 dB)"));
    gain_.onValueChange = [this] { actions_.setTrackGainDb(static_cast<float>(gain_.getValue())); };
    addAndMakeVisible(gain_);

    mute_.setButtonText(TRANS("Mute"));
    mute_.setTitle(TRANS("Mute instrument"));
    mute_.setClickingTogglesState(true);
    mute_.setTooltip(TRANS("Silence the instrument (M)"));
    mute_.onClick = [this] { actions_.setTrackMuted(mute_.getToggleState()); };
    addAndMakeVisible(mute_);

    meter_.setTitle(TRANS("Instrument level"));
    addAndMakeVisible(meter_);
}

void TrackStrip::show(const application::AppState& state)
{
    const auto& names = state.audio.setup ? state.audio.setup->inputNames : std::vector<std::string>{};
    if (names != inputNames_) {
        inputNames_ = names;
        choices_ = inputChoices(names);
        fill(input_, choices_, state.track.input);
    } else {
        select(input_, choices_, state.track.input);
    }
    lockWhileRecording(input_, state, TRANS("The input your instrument is plugged into"));
    setGain(gain_, state.track.gainDb);
    mute_.setToggleState(state.track.muted, ::juce::dontSendNotification);
    meter_.setReadings(state.track.meterLeft, state.track.meterRight);
}

void TrackStrip::paint(::juce::Graphics& g)
{
    paintPanel(g, getLocalBounds());
}

void TrackStrip::resized()
{
    auto area = getLocalBounds().reduced(theme::space4);
    auto header = area.removeFromTop(theme::controlHeight);
    mute_.setBounds(header.removeFromRight(theme::smallButtonWidth));
    heading_.setBounds(header);
    area.removeFromTop(theme::space6); // room for the attached field label
    input_.setBounds(area.removeFromTop(theme::controlHeight));
    area.removeFromTop(theme::space6);
    gain_.setBounds(area.removeFromTop(theme::controlHeight));
    meter_.setBounds(area.removeFromBottom(theme::controlHeight));
}

MonitorStrip::MonitorStrip(application::AppActions& actions)
    : actions_(actions)
    , gain_(TRANS("Monitor volume"))
{
    setTitle(TRANS("Monitor"));
    setFocusContainerType(::juce::Component::FocusContainerType::focusContainer);
    styleHeading(heading_, TRANS("Monitor"));
    addAndMakeVisible(heading_);

    styleFieldLabel(outputsLabel_, TRANS("Outputs"), outputs_);
    outputs_.setTooltip(TRANS("The outputs your headphones or speakers are connected to"));
    outputs_.setTextWhenNothingSelected(TRANS("Choose outputs"));
    outputs_.onChange = [this] {
        const int index = outputs_.getSelectedId() - 1;
        if (index >= 0 && static_cast<std::size_t>(index) < choices_.size()) {
            actions_.selectMonitorOutputs(choices_[static_cast<std::size_t>(index)].value);
        }
    };
    addAndMakeVisible(outputs_);

    styleFieldLabel(gainLabel_, TRANS("Volume"), gain_);
    gain_.setTooltip(TRANS("Monitor volume (arrow keys: 1 dB, with Shift: 0.1 dB; double-click: 0 dB)"));
    gain_.onValueChange = [this] { actions_.setMonitorGainDb(static_cast<float>(gain_.getValue())); };
    addAndMakeVisible(gain_);

    settings_.setComponentID("audioSettings");
    settings_.setButtonText(TRANS("Audio settings..."));
    settings_.setTitle(TRANS("Audio settings"));
    settings_.onClick = [this] { actions_.openAudioSettings(); };
    addAndMakeVisible(settings_);
}

void MonitorStrip::show(const application::AppState& state)
{
    const auto& names = state.audio.setup ? state.audio.setup->outputNames : std::vector<std::string>{};
    if (names != outputNames_) {
        outputNames_ = names;
        choices_ = outputChoices(names);
        fill(outputs_, choices_, state.monitor.outputs);
    } else {
        select(outputs_, choices_, state.monitor.outputs);
    }
    setGain(gain_, state.monitor.gainDb);
    lockWhileRecording(
        settings_, state, TRANS("Choose the audio driver, device, sample rate, buffer size and channels"));
}

void MonitorStrip::paint(::juce::Graphics& g)
{
    paintPanel(g, getLocalBounds());
}

void MonitorStrip::resized()
{
    auto area = getLocalBounds().reduced(theme::space4);
    heading_.setBounds(area.removeFromTop(theme::controlHeight));
    area.removeFromTop(theme::space6);
    outputs_.setBounds(area.removeFromTop(theme::controlHeight));
    area.removeFromTop(theme::space6);
    gain_.setBounds(area.removeFromTop(theme::controlHeight));
    settings_.setBounds(area.removeFromBottom(theme::controlHeight));
}

} // namespace gc::adapters
