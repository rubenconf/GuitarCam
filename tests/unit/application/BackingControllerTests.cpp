// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The backing track and the countdown through the running application, with fakes for every port.

#include "core/audio/Transport.h"
#include "core/record/TakeMetadata.h"
#include "unit/application/AppHarness.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>
#include <utility>

using gc::application::BackingState;
using gc::application::BackingStatus;
using gc::audio::TrackId;
using gc::audio::TransportState;
using gc::test::App;

namespace {

BackingState backing(const App& app)
{
    return app.controller.state().backing;
}

gc::application::RecordingState recording(const App& app)
{
    return app.controller.state().recording;
}

void choose(App& app, const std::string& file)
{
    app.controller.chooseBackingFile(file);
    REQUIRE(app.eventually([&] { return backing(app).status != BackingStatus::Loading; }));
}

/// The level the player hears on the left.
float heard(App& app)
{
    app.device.runBlock(128);
    return app.device.output(0).front();
}

} // namespace

TEST_CASE("A song loads, plays from the playhead and stops", "[application][backing]")
{
    App app;
    app.run();
    CHECK(backing(app).status == BackingStatus::None);
    app.controller.togglePlayback(); // nothing to play
    CHECK(heard(app) == 0.0F);

    choose(app, "/music/song.mp3");
    CHECK(backing(app).status == BackingStatus::Ready);
    CHECK(backing(app).name == "song.mp3");
    CHECK(backing(app).durationSeconds == Catch::Approx(10.0));
    REQUIRE(backing(app).waveform != nullptr);
    CHECK(backing(app).waveform->size() == 2'000);
    CHECK(backing(app).waveform->front() == 0.25F);
    CHECK(heard(app) == 0.0F);
    CHECK_FALSE(backing(app).positionSeconds.has_value());

    app.controller.setPlayhead(4.0);
    app.controller.togglePlayback();
    CHECK(heard(app) == 0.25F);
    CHECK(backing(app).positionSeconds == Catch::Approx(4.0 + (128.0 / 48'000.0)));

    app.controller.setPlayhead(99.0); // kept within the song; what plays goes there
    CHECK(backing(app).playheadSeconds == Catch::Approx(10.0));
    app.controller.setPlayhead(2.0);
    CHECK(heard(app) == 0.25F);
    CHECK(backing(app).positionSeconds == Catch::Approx(2.0 + (128.0 / 48'000.0)));

    app.controller.togglePlayback();
    for (int block = 0; block < 10; ++block) {
        app.device.runBlock(128);
    }
    CHECK_FALSE(backing(app).positionSeconds.has_value());
    CHECK(backing(app).playheadSeconds == Catch::Approx(2.0)); // Stop goes back to it

    app.controller.removeBacking();
    CHECK(backing(app).status == BackingStatus::None);
    CHECK(backing(app).waveform == nullptr);
}

TEST_CASE("The song, its playhead, volume and plugins come back at the next start", "[application][backing]")
{
    App app;
    app.run();
    choose(app, "/music/song.mp3");
    app.controller.setPlayhead(3.5);
    app.controller.setBackingGainDb(-6.0F);
    app.controller.setBackingMuted(true);

    app.restart();
    REQUIRE(app.eventually([&] { return backing(app).status == BackingStatus::Ready; }));
    CHECK(backing(app).name == "song.mp3");
    CHECK(backing(app).playheadSeconds == Catch::Approx(3.5));
    CHECK(backing(app).gainDb == -6.0F);
    app.controller.togglePlayback();
    CHECK(heard(app) == 0.0F); // muted
    app.controller.setBackingMuted(false);
    for (int block = 0; block < 20; ++block) {
        app.device.runBlock(128);
    }
    CHECK(heard(app) == Catch::Approx(0.25F * 0.5012F).margin(0.0001));
}

TEST_CASE("A song that is gone says so, and takes still work without it", "[application][backing]")
{
    App app;
    app.run();
    choose(app, "/music/missing.mp3");
    CHECK(backing(app).status == BackingStatus::Failed);
    CHECK(backing(app).name == "missing.mp3");
    REQUIRE(backing(app).problem.has_value());
    CHECK(backing(app).problem->code == gc::ErrorCode::NotFound);
    const int loads = app.backingLoader.loads;
    app.timer.fire(5);
    CHECK(app.backingLoader.loads == loads); // not tried over and over

    app.controller.toggleRecording();
    CHECK(recording(app).transport == TransportState::Recording);
    CHECK_FALSE(app.takes.takes.begin()->second.backing.has_value());
}

TEST_CASE("Another device rate loads the song again; choosing another song drops the first", "[application][backing]")
{
    App app;
    app.run();
    choose(app, "/music/song.mp3");
    app.controller.setPlayhead(3.0);
    CHECK(app.engine.format().sampleRate == 48'000.0);

    auto faster = gc::test::appFormat;
    faster.sampleRate = 96'000.0;
    app.device.changeFormat(faster);
    REQUIRE(
        app.eventually([&] { return app.backingLoader.loads == 2 && backing(app).status == BackingStatus::Ready; }));
    CHECK(backing(app).durationSeconds == Catch::Approx(10.0));
    CHECK(backing(app).playheadSeconds == Catch::Approx(3.0));

    app.backingLoader.hold = true;
    app.controller.chooseBackingFile("/music/slow.flac");
    CHECK(backing(app).status == BackingStatus::Loading);
    app.controller.chooseBackingFile("/music/other.flac"); // cancels the slow one
    app.backingLoader.hold = false;
    REQUIRE(app.eventually([&] { return backing(app).status == BackingStatus::Ready; }));
    CHECK(app.backingLoader.cancelled == 1);
    CHECK(backing(app).name == "other.flac");
    CHECK(backing(app).playheadSeconds == 0.0);
}

TEST_CASE("A take over a song starts at the playhead, records it and stops it", "[application][backing][recording]")
{
    App app;
    app.run();
    choose(app, "/music/song.mp3");
    app.controller.setPlayhead(1.5);
    app.controller.toggleRecording();
    REQUIRE(recording(app).transport == TransportState::Recording);
    CHECK(heard(app) == 0.25F);

    // While it records, the song is what it is.
    app.controller.togglePlayback();
    app.controller.setPlayhead(8.0);
    app.controller.chooseBackingFile("/music/other.mp3");
    app.controller.removeBacking();
    CHECK(backing(app).name == "song.mp3");
    CHECK(backing(app).playheadSeconds == Catch::Approx(1.5));
    CHECK(heard(app) == 0.25F);

    app.controller.toggleRecording();
    for (int block = 0; block < 10; ++block) {
        app.device.runBlock(128);
    }
    CHECK_FALSE(backing(app).positionSeconds.has_value());
    REQUIRE(app.eventually(
        [&] { return recording(app).transport == TransportState::Stopped && recording(app).videosToMake == 0; }));

    const auto take = app.takes.takes.begin()->second;
    REQUIRE(take.backing.has_value());
    CHECK(take.backing->file == "song.mp3");
    CHECK(take.backing->startSeconds == 1.5);
    REQUIRE(app.audioFiles.files.size() == 3);
    const auto& stem = *app.audioFiles.files[2];
    CHECK(stem.path.filename() == "backing.wav");
    CHECK(stem.frames() == take.audioFrames);
    CHECK(stem.left.front() == 0.25F);
    CHECK(app.finalizer.runs == 1);
}

TEST_CASE("Record waits while the song loads", "[application][backing][recording]")
{
    App app;
    app.run();
    app.backingLoader.hold = true;
    app.controller.chooseBackingFile("/music/slow.flac");
    app.controller.toggleRecording();
    CHECK(recording(app).transport == TransportState::Stopped);
    CHECK(app.takes.takes.empty());
    app.backingLoader.hold = false;
    REQUIRE(app.eventually([&] { return backing(app).status == BackingStatus::Ready; }));
    app.controller.toggleRecording();
    CHECK(recording(app).transport == TransportState::Recording);
}

TEST_CASE("The plugin intents act on the chain the panel shows", "[application][backing][plugins]")
{
    App app;
    app.run();
    app.controller.showPluginsOf(TrackId::Backing);
    CHECK(app.controller.state().pluginTrack == TrackId::Backing);
    app.controller.addPluginFromFile("/x/Amp.vst3");
    app.controller.showPluginsOf(TrackId::Instrument); // the scan ends later: the plugin still goes where it was asked
    gc::plugins::ScanResult found;
    found.found.push_back(gc::test::fakePlugin("Amp"));
    app.pluginHost.finishScan(std::move(found));
    app.controller.showPluginsOf(TrackId::Backing);
    CHECK(app.controller.state().backing.plugins.size() == 1);
    CHECK(app.controller.state().track.plugins.empty());
    CHECK(app.controller.state().shownPlugins().size() == 1);
    app.controller.setPluginBypassed(0, true);
    CHECK(app.controller.state().backing.plugins.front().bypassed);

    app.restart();
    CHECK(app.controller.state().backing.plugins.size() == 1);
    CHECK(app.controller.state().backing.plugins.front().bypassed);
    app.controller.removePlugin(0); // the instrument's chain is shown again: nothing to remove there
    CHECK(app.controller.state().backing.plugins.size() == 1);
}

TEST_CASE("Record waits for the countdown; pressing it again cancels", "[application][recording][countdown]")
{
    App app;
    app.run();
    app.controller.setCountdownSeconds(3);
    CHECK(recording(app).countdownSeconds == 3);
    CHECK(app.storedSettings().recording.countdownSeconds == 3);

    app.controller.toggleRecording();
    CHECK(recording(app).transport == TransportState::Stopped);
    CHECK(recording(app).countdownLeft == 3);
    app.timer.fire(60); // 2 s
    CHECK(recording(app).countdownLeft == 1);
    CHECK(app.takes.takes.empty());

    app.controller.toggleRecording();
    CHECK_FALSE(recording(app).countdownLeft.has_value());
    app.timer.fire(100);
    CHECK(app.takes.takes.empty());

    app.controller.toggleRecording();
    app.timer.fire(89);
    CHECK(recording(app).transport == TransportState::Stopped);
    app.timer.fire(1);
    CHECK(recording(app).transport == TransportState::Recording);
    CHECK_FALSE(recording(app).countdownLeft.has_value());
}

TEST_CASE("The countdown ends with the audio device, and stays within its limits", "[application][countdown]")
{
    App app;
    app.run();
    app.controller.setCountdownSeconds(-5);
    CHECK(recording(app).countdownSeconds == 0);
    app.controller.setCountdownSeconds(1'000);
    CHECK(recording(app).countdownSeconds == gc::application::maxCountdownSeconds);

    app.controller.toggleRecording();
    REQUIRE(recording(app).countdownLeft.has_value());
    app.device.loseDevice("unplugged");
    app.timer.fire();
    CHECK_FALSE(recording(app).countdownLeft.has_value());
    app.controller.toggleRecording(); // no device: no countdown either
    CHECK_FALSE(recording(app).countdownLeft.has_value());
}
