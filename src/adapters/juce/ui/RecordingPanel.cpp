// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/RecordingPanel.h"

#include "adapters/juce/ui/CameraText.h"
#include "adapters/juce/ui/RecordingText.h"
#include "adapters/juce/ui/Theme.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace gc::adapters {

namespace {

using audio::TransportState;

constexpr int timeHeight = 44;
constexpr int statusHeight = 48; // two lines, or one and the progress bar
constexpr int recordHeight = 48;
constexpr int progressHeight = 20;
constexpr int contentWidth = 320; // in a wide panel the controls do not stretch across it
constexpr std::array countdownChoices{0, 3, 5, 10, 15, 20, 30, 45, 60}; // seconds
constexpr const char* recordSymbol = "\xe2\x97\x8f ";                   // "● "
constexpr const char* stopSymbol = "\xe2\x96\xa0 ";                     // "■ "

} // namespace

RecordingPanel::RecordingPanel(application::AppActions& actions, std::function<void()> onSettings)
{
    setTitle(TRANS("Recording"));
    setComponentID("transport");
    setFocusContainerType(::juce::Component::FocusContainerType::focusContainer);

    record_.setComponentID("record");
    record_.onClick = [&actions] { actions.toggleRecording(); };
    addAndMakeVisible(record_);

    countdown_.setComponentID("countdown");
    countdown_.setTitle(TRANS("Countdown"));
    for (const int seconds : countdownChoices) {
        countdown_.addItem(::juce::String{seconds} + " s", seconds + 1); // ids from 1
    }
    countdown_.onChange = [this, &actions] { actions.setCountdownSeconds(countdown_.getSelectedId() - 1); };
    addAndMakeVisible(countdown_);

    time_.setComponentID("time");
    time_.setFont(::juce::Font{theme::timerFont()});
    time_.setJustificationType(::juce::Justification::centred);
    addAndMakeVisible(time_);

    status_.setComponentID("status");
    status_.setFont(::juce::Font{theme::bodyFont()});
    status_.setJustificationType(::juce::Justification::centred);
    status_.setMinimumHorizontalScale(1.0F); // wrap, never squeeze the letters
    addAndMakeVisible(status_);

    progressBar_.setTitle(TRANS("Making the video"));
    progressBar_.setColour(::juce::ProgressBar::backgroundColourId, theme::surface); // visible on the bar's panel
    addChildComponent(progressBar_);

    cancel_.setComponentID("cancelFinalize");
    cancel_.onClick = [&actions] { actions.cancelFinalize(); };
    addChildComponent(cancel_);

    openFolder_.setComponentID("openTake");
    openFolder_.setButtonText(TRANS("Open folder"));
    openFolder_.setTooltip(TRANS("Show the last take's files"));
    openFolder_.onClick = [this] {
        if (savedTake_) {
            ::juce::File{pathText(*savedTake_)}.startAsProcess();
        }
    };
    addAndMakeVisible(openFolder_);

    settings_.setComponentID("settings");
    settings_.setButtonText(TRANS("Settings..."));
    settings_.setTooltip(TRANS("Takes folder, sync and logs (Ctrl+,)"));
    settings_.onClick = std::move(onSettings);
    addAndMakeVisible(settings_);
}

void RecordingPanel::showRecordButton(const application::AppState& state)
{
    const auto transport = state.recording.transport;
    const bool recording = transport == TransportState::Recording;
    const bool waiting = state.recording.countdownLeft.has_value();
    const bool deviceRuns = state.audio.status == application::AudioDeviceStatus::Running;
    const bool songLoads = state.backing.status == application::BackingStatus::Loading;
    const auto stop = waiting ? TRANS("Cancel") : TRANS("Stop");
    record_.setButtonText(recording || waiting ? utf8(stopSymbol) + stop : utf8(recordSymbol) + TRANS("Record"));
    const auto idleTitle = waiting ? TRANS("Cancel the countdown") : TRANS("Record");
    record_.setTitle(recording ? TRANS("Stop recording") : idleTitle);
    record_.setEnabled(recording || (transport == TransportState::Stopped && deviceRuns && !songLoads));
    record_.setColour(::juce::TextButton::buttonColourId, recording || waiting ? theme::textPrimary : theme::recording);
    record_.setColour(::juce::TextButton::textColourOffId, theme::surface);
    if (recording) {
        record_.setTooltip(TRANS("End the take (Space or R)"));
    } else if (waiting) {
        record_.setTooltip(TRANS("Do not start the take (Space or R)"));
    } else if (songLoads) {
        record_.setTooltip(TRANS("The song is still loading"));
    } else if (transport == TransportState::Stopping) {
        record_.setTooltip(TRANS("The last take is still being saved"));
    } else {
        record_.setTooltip(deviceRuns ? TRANS("Start a take (R)") : TRANS("Choose an audio device first"));
    }
}

void RecordingPanel::showCountdown(const application::AppState& state)
{
    lockWhileRecording(countdown_, state, TRANS("Countdown: time to get ready between Record and the take"));
    const int seconds = state.recording.countdownSeconds;
    countdown_.setSelectedId(seconds + 1, ::juce::dontSendNotification);
    const bool waits = state.recording.countdownLeft.has_value();
    if (waits && !countsDown_ && getAccessibilityHandler() != nullptr) {
        ::juce::AccessibilityHandler::postAnnouncement(
            TRANS("The take starts in {seconds} seconds").replace("{seconds}", ::juce::String{seconds}),
            ::juce::AccessibilityHandler::AnnouncementPriority::high);
    }
    countsDown_ = waits;
}

::juce::String RecordingPanel::statusText(const application::RecordingState& recording) const
{
    switch (recording.transport) {
    case TransportState::Recording: {
        const auto health = describeHealth(recording).text;
        const auto label = utf8(recordSymbol) + TRANS("REC");
        return health.isEmpty() ? label : label + utf8(middleDot) + health;
    }
    case TransportState::Stopping:
        return recording.receivingSeconds
            ? TRANS("Receiving the phone's video... {seconds} s left")
                  .replace("{seconds}", ::juce::String{static_cast<int>(std::ceil(*recording.receivingSeconds))})
            : TRANS("Saving the take...");
    case TransportState::Stopped: break;
    }
    if (recording.countdownLeft) {
        return TRANS("Starts in {seconds} s").replace("{seconds}", ::juce::String{*recording.countdownLeft});
    }
    if (recording.videosToMake > 1) {
        return TRANS("Making {count} videos...")
            .replace("{count}", ::juce::String{static_cast<int>(recording.videosToMake)});
    }
    if (recording.videosToMake == 1) {
        return TRANS("Making the video...");
    }
    return savedTake_ ? TRANS("Take saved: {name}").replace("{name}", takeName(*savedTake_)) : ::juce::String{};
}

void RecordingPanel::show(const application::AppState& state)
{
    const auto& recording = state.recording;
    const bool running = recording.transport == TransportState::Recording;
    const bool receiving = recording.receivingSeconds.has_value();
    // The final videos are made in the background: their progress shows between takes, not during one.
    const bool making =
        recording.transport == TransportState::Stopped && recording.videosToMake > 0 && !recording.countdownLeft;
    const bool busy = receiving || making;
    savedTake_ = recording.savedTake;
    showRecordButton(state);
    showCountdown(state);

    time_.setText(describeElapsed(recording.elapsedSeconds), ::juce::dontSendNotification);
    time_.setColour(::juce::Label::textColourId, running ? theme::recording : theme::textSecondary);
    const auto silent = busy ? ::juce::String{} : describeSilentTake(state);
    const bool warns = silent.isNotEmpty() || (running && describeHealth(recording).problem);
    status_.setText(silent.isNotEmpty() ? silent : statusText(recording), ::juce::dontSendNotification);
    status_.setColour(::juce::Label::textColourId, warns ? theme::warning : theme::textPrimary);

    progress_ = receiving ? -1.0 : recording.finalizeProgress; // negative: busy, for an unknown time
    progressBar_.setVisible(busy);
    cancel_.setButtonText(receiving ? TRANS("Finish now") : TRANS("Cancel"));
    cancel_.setTooltip(receiving
            ? TRANS("Do not wait for the rest: make the video with what has arrived")
            : TRANS("Stop making videos. The takes are kept, and GuitarCam offers to finish them next time"));
    cancel_.setVisible(busy);
    openFolder_.setVisible(!busy);
    openFolder_.setEnabled(recording.transport == TransportState::Stopped && savedTake_.has_value());
    resized(); // the status line leaves room for the progress bar
    if (recording.transport != shown_) {
        announce(recording);
        shown_ = recording.transport;
    }
    if (recording.savedTake != announcedTake_) {
        if (recording.savedTake && getAccessibilityHandler() != nullptr) {
            ::juce::AccessibilityHandler::postAnnouncement(
                TRANS("Take saved"), ::juce::AccessibilityHandler::AnnouncementPriority::medium);
        }
        announcedTake_ = recording.savedTake;
    }
}

void RecordingPanel::announce(const application::RecordingState& recording)
{
    if (getAccessibilityHandler() == nullptr) {
        return;
    }
    const auto text = [&]() -> ::juce::String {
        switch (recording.transport) {
        case TransportState::Recording: return TRANS("Recording started");
        case TransportState::Stopping: return TRANS("Recording stopped");
        case TransportState::Stopped: return {}; // "Take saved" is told once its video is made
        }
        return {};
    }();
    if (text.isNotEmpty()) {
        ::juce::AccessibilityHandler::postAnnouncement(text, ::juce::AccessibilityHandler::AnnouncementPriority::high);
    }
}

void RecordingPanel::paint(::juce::Graphics& g)
{
    g.setColour(theme::surfaceRaised.withAlpha(0.5F));
    g.fillRoundedRectangle(getLocalBounds().toFloat(), theme::radiusPanel);
}

void RecordingPanel::resized()
{
    // One block, kept together and centred: the time sits right above Record, also in a wide or tall panel.
    constexpr int height = timeHeight + statusHeight + recordHeight + theme::space2 + theme::controlHeight;
    const auto inside = getLocalBounds().reduced(theme::space4);
    auto area =
        inside.withSizeKeepingCentre(std::min(inside.getWidth(), contentWidth), std::min(inside.getHeight(), height));
    time_.setBounds(area.removeFromTop(timeHeight));
    auto status = area.removeFromTop(statusHeight);
    progressBar_.setBounds(status.withTop(status.getBottom() - progressHeight));
    status_.setBounds(progressBar_.isVisible() ? status.withTrimmedBottom(progressHeight) : status);

    auto start = area.removeFromTop(recordHeight);
    countdown_.setBounds(start.removeFromRight(theme::smallButtonWidth));
    start.removeFromRight(theme::space2);
    record_.setBounds(start);

    auto buttons = area.removeFromBottom(theme::controlHeight);
    const auto side = buttons.removeFromLeft((buttons.getWidth() - theme::space2) / 2);
    cancel_.setBounds(side); // takes the place of "Open folder" while the video is made
    openFolder_.setBounds(side);
    buttons.removeFromLeft(theme::space2);
    settings_.setBounds(buttons);
}

} // namespace gc::adapters
