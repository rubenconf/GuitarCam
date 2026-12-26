// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The backing strip, its waveform, the plugin switch and the countdown.

#include "adapters/juce/ui/BackingStrip.h"
#include "adapters/juce/ui/MainWindow.h"
#include "adapters/juce/ui/RecordingPanel.h"
#include "adapters/juce/ui/RecordingText.h"
#include "adapters/juce/ui/VideoView.h"
#include "adapters/juce/ui/WaveformView.h"
#include "core/video/FrameBuffer.h"
#include "integration/juce_ui/RecordingActions.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <string>
#include <vector>

using gc::application::AppState;
using gc::application::BackingStatus;
using gc::test::RecordingActions;

namespace {

/// Finds a component by its id, at any depth.
template <typename Type>
Type& find(juce::Component& parent, const juce::String& id)
{
    Type* found = nullptr;
    const auto search = [&](const auto& self, juce::Component& component) -> void {
        for (auto* child : component.getChildren()) {
            if (child->getComponentID() == id) {
                found = dynamic_cast<Type*>(child);
            }
            self(self, *child);
        }
    };
    search(search, parent);
    REQUIRE(found != nullptr);
    return *found;
}

AppState withSong(BackingStatus status)
{
    AppState state;
    state.audio.status = gc::application::AudioDeviceStatus::Running;
    state.backing.status = status;
    state.backing.name = "song.mp3";
    state.track.input = gc::audio::InputSource::mono(0);
    if (status == BackingStatus::Ready) {
        state.backing.durationSeconds = 238.0;
        state.backing.playheadSeconds = 42.0;
        state.backing.waveform = std::make_shared<const std::vector<float>>(2'000, 0.5F);
    }
    return state;
}

juce::String text(juce::Component& parent, const juce::String& id)
{
    return find<juce::Label>(parent, id).getText();
}

} // namespace

TEST_CASE("Without a song the strip is one line that offers to choose one", "[juce_ui][backing]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::BackingStrip strip{actions};
    strip.show(withSong(BackingStatus::None));
    const int oneLine = strip.preferredHeight();
    CHECK(find<juce::Button>(strip, "chooseSong").isVisible());
    CHECK_FALSE(find<juce::Button>(strip, "play").isVisible());

    strip.show(withSong(BackingStatus::Ready));
    CHECK(strip.preferredHeight() > oneLine);
    CHECK_FALSE(find<juce::Button>(strip, "chooseSong").isVisible());
}

TEST_CASE("The strip plays the song and shows where it is", "[juce_ui][backing]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::BackingStrip strip{actions};
    auto state = withSong(BackingStatus::Ready);
    strip.show(state);
    CHECK(text(strip, "songName") == "song.mp3");
    CHECK(text(strip, "songTime") == "0:42 / 3:58");
    auto& play = find<juce::Button>(strip, "play");
    CHECK(play.getButtonText() == "Play");
    play.onClick();
    CHECK(actions.intents.back() == "togglePlayback");

    state.backing.positionSeconds = 60.0;
    strip.show(state);
    CHECK(play.getButtonText() == "Stop");
    CHECK(text(strip, "songTime") == "1:00 / 3:58");

    auto& mute = find<juce::Button>(strip, "muteBacking");
    mute.setToggleState(true, juce::dontSendNotification);
    mute.onClick();
    CHECK(actions.intents.back() == "setBackingMuted 1");
    CHECK(strip.menu().getNumItems() == 2);

    state.recording.transport = gc::audio::TransportState::Recording;
    strip.show(state);
    CHECK_FALSE(play.isEnabled());
    CHECK_FALSE(find<juce::Component>(strip, "waveform").isEnabled());
    CHECK(mute.isEnabled());
}

TEST_CASE("A song that cannot be used says why and can be replaced", "[juce_ui][backing]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::BackingStrip strip{actions};
    auto state = withSong(BackingStatus::Failed);
    juce::StringArray messages;
    for (const auto code : {gc::ErrorCode::NotFound, gc::ErrorCode::PermissionDenied, gc::ErrorCode::OutOfRange,
             gc::ErrorCode::ResourceExhausted, gc::ErrorCode::InvalidArgument}) {
        state.backing.problem = gc::Error{.code = code, .message = "x", .context = {}};
        strip.show(state);
        CHECK(find<juce::Label>(strip, "songMessage").isVisible());
        CHECK(messages.addIfNotAlreadyThere(text(strip, "songMessage")));
    }
    CHECK_FALSE(find<juce::Button>(strip, "play").isEnabled());
}

TEST_CASE("The waveform moves the playhead with the mouse's place and the keyboard", "[juce_ui][backing]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    gc::adapters::WaveformView waveform;
    waveform.setBounds(0, 0, 402, 72);
    const auto levels = std::make_shared<const std::vector<float>>(2'000, 0.5F);
    waveform.show(levels, 100.0, 42.0, 42.0);
    std::vector<double> values;
    waveform.onValueChange = [&] { values.push_back(waveform.getValue()); };
    const auto press = [&](int key) { return waveform.keyPressed(juce::KeyPress{key}); };

    CHECK(waveform.getPositionOfValue(50.0) == 201.0F);
    CHECK(waveform.getTextFromValue(75.0) == "1:15");
    CHECK(press(juce::KeyPress::rightKey));
    CHECK(press(juce::KeyPress::pageDownKey));
    CHECK(press(juce::KeyPress::leftKey));
    CHECK(press(juce::KeyPress::pageUpKey));
    CHECK(press(juce::KeyPress::homeKey));
    CHECK(values == std::vector{43.0, 53.0, 52.0, 42.0, 0.0});
    CHECK_FALSE(press(juce::KeyPress::spaceKey)); // the window plays the song with it

    waveform.show(levels, 100.0, 10.0, 10.0); // a new state is not a change by the player
    CHECK(waveform.getValue() == 10.0);
    CHECK(values.size() == 5);
}

TEST_CASE("A take without an input says what it will have", "[juce_ui][backing]")
{
    auto state = withSong(BackingStatus::None);
    CHECK(gc::adapters::describeSilentTake(state).isEmpty());
    state.track.input = gc::audio::InputSource::none();
    CHECK(gc::adapters::describeSilentTake(state).contains("silent"));
    state.backing.status = BackingStatus::Ready;
    CHECK(gc::adapters::describeSilentTake(state).contains("only the song"));
}

TEST_CASE("The main window plays with Space and switches the plugin chain", "[juce_ui][backing]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::video::FrameBuffer preview;
    gc::adapters::MainWindow window{"GuitarCam", actions, preview};
    auto& content = *window.getContentComponent();
    auto& backing = find<juce::Button>(content, "backingPlugins");

    auto state = withSong(BackingStatus::None);
    window.show(state);
    CHECK_FALSE(backing.isVisible()); // no song: only the instrument has plugins

    state = withSong(BackingStatus::Ready);
    window.show(state);
    CHECK(backing.isVisible());
    CHECK_FALSE(backing.getToggleState());
    backing.onClick();
    CHECK(actions.intents.back() == "showPluginsOf backing");
    state.pluginTrack = gc::audio::TrackId::Backing;
    window.show(state);
    CHECK(backing.getToggleState());

    CHECK(content.keyPressed(juce::KeyPress{juce::KeyPress::spaceKey}));
    CHECK(actions.intents.back() == "togglePlayback");
    const auto count = actions.intents.size();
    CHECK(content.keyPressed(juce::KeyPress{juce::KeyPress::spaceKey})); // held: it repeats
    CHECK(actions.intents.size() == count);
}

TEST_CASE("Space ends the take, or cancels its countdown, instead of playing the song", "[juce_ui][recording]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::video::FrameBuffer preview;
    gc::adapters::MainWindow window{"GuitarCam", actions, preview};
    auto& content = *window.getContentComponent();
    auto state = withSong(BackingStatus::Ready);

    SECTION("recording")
    {
        state.recording.transport = gc::audio::TransportState::Recording;
    }
    SECTION("countdown")
    {
        state.recording.countdownLeft = 3;
    }
    window.show(state);
    CHECK(content.keyPressed(juce::KeyPress{juce::KeyPress::spaceKey}));
    CHECK(actions.intents.back() == "toggleRecording");
    const auto count = actions.intents.size();
    window.show(withSong(BackingStatus::Ready));
    CHECK(content.keyPressed(juce::KeyPress{juce::KeyPress::spaceKey})); // still held: the song must not start
    CHECK(actions.intents.size() == count);
}

TEST_CASE("The countdown is chosen next to Record, which then cancels it", "[juce_ui][countdown]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::RecordingPanel panel{actions, [] {}};
    auto state = withSong(BackingStatus::None);
    state.recording.countdownSeconds = 10;
    panel.show(state);
    auto& choice = find<juce::ComboBox>(panel, "countdown");
    CHECK(choice.getText() == "10 s");
    choice.setSelectedId(31, juce::sendNotificationSync);
    CHECK(actions.intents.back() == "setCountdownSeconds 30");

    state.recording.countdownLeft = 7;
    panel.show(state);
    auto& record = find<juce::Button>(panel, "record");
    CHECK(record.getButtonText().contains("Cancel"));
    CHECK(record.isEnabled());
    CHECK(text(panel, "status").contains("7 s"));

    gc::video::FrameBuffer preview;
    gc::adapters::VideoView video{actions, preview};
    video.show(state);
    CHECK(video.messageText().isEmpty()); // the number takes the place of "No camera"
    state.recording.countdownLeft.reset();
    video.show(state);
    CHECK(video.messageText().isNotEmpty());

    state = withSong(BackingStatus::Loading);
    panel.show(state);
    CHECK_FALSE(record.isEnabled()); // the take would lack the song
}
