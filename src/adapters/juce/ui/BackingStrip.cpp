// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/BackingStrip.h"

#include "adapters/juce/ui/RecordingText.h"
#include "adapters/juce/ui/Theme.h"

namespace gc::adapters {

namespace {

using application::BackingStatus;

constexpr int songWidth = 232; // "Play", the time of an hour-long song and "⋯"
constexpr int levelWidth = 240;
constexpr const char* songFiles = "*.mp3;*.wav;*.flac;*.ogg;*.opus;*.m4a;*.aac;*.aif;*.aiff;*.wma";

/// What is wrong with the song and what to do.
::juce::String describeSongProblem(const Error& problem)
{
    switch (problem.code) {
    case ErrorCode::NotFound: return TRANS("The file is not there any more. Choose it again, or another one.");
    case ErrorCode::PermissionDenied: return TRANS("GuitarCam may not read this file. Copy it to another folder.");
    case ErrorCode::OutOfRange: return TRANS("The song is too long: up to 30 minutes.");
    case ErrorCode::ResourceExhausted: return TRANS("There is not enough memory for this song.");
    default: return TRANS("GuitarCam cannot read this file. Choose an audio file, such as MP3, WAV or FLAC.");
    }
}

} // namespace

BackingStrip::BackingStrip(application::AppActions& actions)
    : actions_(actions)
    , gain_(TRANS("Backing track volume"))
{
    setTitle(TRANS("Backing track"));
    setComponentID("backing");
    setFocusContainerType(::juce::Component::FocusContainerType::focusContainer);

    name_.setComponentID("songName");
    name_.setFont(::juce::Font{theme::labelFont()});
    addAndMakeVisible(name_);

    message_.setComponentID("songMessage");
    message_.setFont(::juce::Font{theme::bodyFont()});
    addAndMakeVisible(message_);

    choose_.setComponentID("chooseSong");
    choose_.setButtonText(TRANS("Choose song..."));
    choose_.onClick = [this] { chooseFile(); };
    addAndMakeVisible(choose_);

    play_.setComponentID("play");
    play_.onClick = [this] { actions_.togglePlayback(); };
    addAndMakeVisible(play_);

    time_.setComponentID("songTime");
    time_.setFont(::juce::Font{theme::bodyFont()});
    time_.setColour(::juce::Label::textColourId, theme::textSecondary);
    time_.setJustificationType(::juce::Justification::centred);
    addAndMakeVisible(time_);

    menu_.addItem(TRANS("Choose another song..."), [this] { chooseFile(); });
    menu_.addItem(TRANS("Remove"), [this] { actions_.removeBacking(); });
    more_.setButtonText(::juce::String::fromUTF8("\xe2\x8b\xaf")); // "⋯"
    more_.setTitle(TRANS("More for the backing track"));
    more_.onClick = [this] { menu_.showMenuAsync(::juce::PopupMenu::Options{}.withTargetComponent(more_)); };
    addAndMakeVisible(more_);

    waveform_.setComponentID("waveform");
    waveform_.onValueChange = [this] { actions_.setPlayhead(waveform_.getValue()); };
    addAndMakeVisible(waveform_);

    gain_.setTooltip(TRANS("Backing track volume (arrow keys: 1 dB, with Shift: 0.1 dB; double-click: 0 dB)"));
    gain_.onValueChange = [this] { actions_.setBackingGainDb(static_cast<float>(gain_.getValue())); };
    addAndMakeVisible(gain_);

    mute_.setComponentID("muteBacking");
    mute_.setButtonText(TRANS("Mute"));
    mute_.setTitle(TRANS("Mute backing track"));
    mute_.setClickingTogglesState(true);
    mute_.setTooltip(TRANS("Silence the backing track"));
    mute_.onClick = [this] { actions_.setBackingMuted(mute_.getToggleState()); };
    addAndMakeVisible(mute_);

    meter_.setTitle(TRANS("Backing track level"));
    addAndMakeVisible(meter_);
}

void BackingStrip::show(const application::AppState& state)
{
    const auto& backing = state.backing;
    const bool ready = backing.status == BackingStatus::Ready;
    const bool hasSong = backing.status != BackingStatus::None;
    const bool playing = backing.positionSeconds.has_value();
    shown_ = backing.status;

    const auto name = ::juce::String::fromUTF8(backing.name.c_str());
    name_.setText(hasSong ? name : TRANS("Backing track"), ::juce::dontSendNotification);
    name_.setTooltip(name);
    message_.setText(
        [&]() -> ::juce::String {
            switch (backing.status) {
            case BackingStatus::None: return TRANS("Choose a song to play along with.");
            case BackingStatus::Loading: return TRANS("Loading...");
            case BackingStatus::Failed: return backing.problem ? describeSongProblem(*backing.problem) : "";
            case BackingStatus::Ready: break;
            }
            return {};
        }(),
        ::juce::dontSendNotification);
    message_.setColour(
        ::juce::Label::textColourId, backing.status == BackingStatus::Failed ? theme::warning : theme::textSecondary);

    play_.setButtonText(playing ? TRANS("Stop") : TRANS("Play"));
    lockWhileRecording(play_, state,
        playing ? TRANS("Stop and go back to the start mark (Space)") : TRANS("Play from the start mark (Space)"));
    play_.setEnabled(play_.isEnabled() && ready && state.audio.status == application::AudioDeviceStatus::Running);
    lockWhileRecording(more_, state, TRANS("Another song, or none"));
    lockWhileRecording(choose_, state, TRANS("MP3, WAV, FLAC and other audio files, up to 30 minutes"));
    waveform_.setEnabled(!state.recording.structureLocked());

    const double position = backing.positionSeconds.value_or(backing.playheadSeconds);
    time_.setText(
        ready ? describeElapsed(position) + " / " + describeElapsed(backing.durationSeconds) : ::juce::String{},
        ::juce::dontSendNotification);
    waveform_.show(backing.waveform, backing.durationSeconds, backing.playheadSeconds, position);
    if (!gain_.isMouseButtonDown() && gain_.getValue() != static_cast<double>(backing.gainDb)) {
        gain_.setValue(backing.gainDb, ::juce::dontSendNotification);
    }
    mute_.setToggleState(backing.muted, ::juce::dontSendNotification);
    meter_.setReadings(backing.meterLeft, backing.meterRight);

    choose_.setVisible(!hasSong);
    message_.setVisible(!ready);
    waveform_.setVisible(ready);
    for (auto* control : std::initializer_list<::juce::Component*>{&play_, &time_, &more_, &gain_, &mute_, &meter_}) {
        control->setVisible(hasSong);
    }
}

int BackingStrip::preferredHeight() const
{
    const int rows = shown_ == BackingStatus::None ? 1 : 2;
    return (rows * theme::controlHeight) + ((rows + 1) * theme::space2);
}

void BackingStrip::chooseFile()
{
    chooser_ = std::make_unique<::juce::FileChooser>(TRANS("Choose a song"), ::juce::File{}, songFiles);
    chooser_->launchAsync(::juce::FileBrowserComponent::openMode | ::juce::FileBrowserComponent::canSelectFiles,
        [this](const ::juce::FileChooser& chooser) {
            const auto file = chooser.getResult();
            if (file != ::juce::File{}) {
                actions_.chooseBackingFile(file.getFullPathName().toStdString());
            }
        });
}

void BackingStrip::paint(::juce::Graphics& g)
{
    g.setColour(theme::surfaceRaised.withAlpha(0.5F));
    g.fillRoundedRectangle(getLocalBounds().toFloat(), theme::radiusPanel);
}

void BackingStrip::resized()
{
    auto area = getLocalBounds().reduced(theme::space4, theme::space2);
    if (shown_ == BackingStatus::None) {
        choose_.setBounds(area.removeFromRight(theme::buttonWidth));
        name_.setBounds(area.removeFromLeft(songWidth / 2));
        area.removeFromLeft(theme::space2);
        message_.setBounds(area);
        return;
    }
    auto song = area.removeFromLeft(songWidth);
    area.removeFromLeft(theme::space4);
    auto level = area.removeFromRight(levelWidth);
    area.removeFromRight(theme::space4);
    waveform_.setBounds(area);
    message_.setBounds(area);

    name_.setBounds(song.removeFromTop(theme::controlHeight));
    song.removeFromTop(theme::space2);
    play_.setBounds(song.removeFromLeft(theme::smallButtonWidth));
    more_.setBounds(song.removeFromRight(theme::controlHeight));
    time_.setBounds(song);

    gain_.setBounds(level.removeFromTop(theme::controlHeight));
    level.removeFromTop(theme::space2);
    mute_.setBounds(level.removeFromRight(theme::smallButtonWidth));
    level.removeFromRight(theme::space2);
    meter_.setBounds(level);
}

} // namespace gc::adapters
