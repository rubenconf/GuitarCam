// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Takes through the running application with fakes for every port: what the player does, what happens to the take's
// files and metadata, and what the UI is told.

#include "core/audio/Transport.h"
#include "core/record/TakeFolder.h"
#include "core/record/TakeMetadata.h"
#include "core/video/VideoCapture.h"
#include "unit/application/AppHarness.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>

using gc::application::CameraStatus;
using gc::application::RecordingState;
using gc::audio::InputSource;
using gc::audio::TransportState;
using gc::record::TakeMetadata;
using gc::record::TakeState;
using gc::test::App;

namespace {

constexpr std::size_t blockFrames = 128;
constexpr const char* takeName = "2026-12-24_20-05-09"; // the harness clock

RecordingState recording(const App& app)
{
    return app.controller.state().recording;
}

void runBlocks(App& app, int count)
{
    for (int i = 0; i < count; ++i) {
        app.device.runBlock(blockFrames, gc::video::VideoCapture::steadyNanoseconds());
    }
}

/// Starts a take and records `blocks` audio blocks.
void record(App& app, int blocks)
{
    app.controller.toggleRecording();
    REQUIRE(recording(app).transport == TransportState::Recording);
    runBlocks(app, blocks);
}

/// Waits until every take is finalized (or finalize failed); one more block lets the engine let go of the take.
void waitUntilStopped(App& app)
{
    if (app.device.isOpen()) {
        runBlocks(app, 1);
    }
    REQUIRE(app.eventually(
        [&] { return recording(app).transport == TransportState::Stopped && recording(app).videosToMake == 0; }));
}

TakeMetadata onlyTake(const App& app)
{
    REQUIRE(app.takes.takes.size() == 1);
    return app.takes.takes.begin()->second;
}

std::filesystem::path takeFolder(const App& app)
{
    return app.takesFolder.path() / takeName;
}

void chooseCamera(App& app)
{
    app.controller.openCameraPicker();
    app.controller.chooseCameraMode(app.camera().picker.modes.front());
    REQUIRE(app.eventually([&] { return app.camera().status == CameraStatus::Running; }));
}

/// The fake writers keep the stems in memory; recovery looks for the file.
void putStemOnDisk(const App& app)
{
    std::ofstream{takeFolder(app) / gc::record::take_files::processedStem} << "wav";
}

} // namespace

TEST_CASE("A take is recorded, finalized and reported", "[application][recording]")
{
    App app;
    app.run();
    app.controller.selectTrackInput(InputSource::stereo(0, 1));
    record(app, 4);

    CHECK(app.power.awake);
    CHECK(std::filesystem::is_directory(takeFolder(app)));
    CHECK(onlyTake(app).state == TakeState::Recording);
    CHECK(app.eventually([&] { return recording(app).elapsedSeconds == Catch::Approx(4 * 128 / 48'000.0); }));

    app.controller.toggleRecording();
    CHECK(recording(app).transport == TransportState::Stopping);
    CHECK_FALSE(app.power.awake);
    waitUntilStopped(app);

    CHECK(recording(app).savedTake == takeFolder(app));
    CHECK_FALSE(recording(app).problem.has_value());
    CHECK(app.finalizer.runs == 1);
    REQUIRE(app.audioFiles.files.size() == 2);
    const auto& dry = *app.audioFiles.files[0];
    const auto& processed = *app.audioFiles.files[1];
    CHECK(dry.path == takeFolder(app) / "instrument_dry.wav");
    CHECK(dry.channels == 2);
    CHECK(processed.path == takeFolder(app) / "instrument.wav");
    CHECK(dry.frames() == 4 * blockFrames);
    CHECK(processed.frames() == 4 * blockFrames);
    CHECK(dry.completed);

    const auto take = onlyTake(app);
    CHECK(take.state == TakeState::Finalized);
    CHECK(take.startedAt == "2026-12-24T20:05:09");
    CHECK(take.appVersion == "1.2.3");
    CHECK(take.audioDevice == "Fake: Fake device");
    CHECK(take.audioFrames == 4 * blockFrames);
    CHECK(take.dryChannels == 2);
    CHECK(take.duplicatedFrames == 3);
    CHECK_FALSE(take.camera.has_value());
}

TEST_CASE("The next take starts at once while the videos are made in the background, one after another",
    "[application][recording]")
{
    App app;
    app.run();
    app.finalizer.hold = true; // the first video is still being made while the next take records
    record(app, 2);
    app.controller.toggleRecording();
    runBlocks(app, 1);
    REQUIRE(app.eventually([&] { return app.finalizer.runs == 1; }));
    CHECK(recording(app).transport == TransportState::Stopped);
    CHECK(recording(app).videosToMake == 1);

    record(app, 3);
    CHECK(recording(app).videosToMake == 1);
    app.controller.toggleRecording();
    runBlocks(app, 1);
    REQUIRE(app.eventually([&] { return recording(app).transport == TransportState::Stopped; }));
    CHECK(recording(app).videosToMake == 2);
    CHECK(app.finalizer.runs == 1); // never two at once
    app.finalizer.hold = false;

    waitUntilStopped(app);
    CHECK(app.finalizer.runs == 2);
    REQUIRE(app.takes.takes.size() == 2);
    for (const auto& [folder, take] : app.takes.takes) {
        CAPTURE(folder);
        CHECK(take.state == TakeState::Finalized);
    }
    const auto second = app.takesFolder.path() / (std::string{takeName} + "_2");
    CHECK(app.takes.takes.at(second).audioFrames == 3 * blockFrames);
    CHECK(recording(app).savedTake == second);
}

TEST_CASE("Cancelling leaves every take still waiting for its video to the next start", "[application][recording]")
{
    App app;
    app.run();
    app.finalizer.hold = true;
    for (int take = 0; take < 2; ++take) {
        record(app, 1);
        app.controller.toggleRecording();
        runBlocks(app, 1);
        REQUIRE(app.eventually([&] { return recording(app).transport == TransportState::Stopped; }));
    }
    CHECK(recording(app).videosToMake == 2);
    app.controller.cancelFinalize();
    waitUntilStopped(app);
    CHECK(app.finalizer.runs == 1);
    for (const auto& [folder, take] : app.takes.takes) {
        CAPTURE(folder);
        CHECK(take.state == TakeState::Recorded);
    }
}

TEST_CASE(
    "The running camera is recorded, and its first position is stored during the take", "[application][recording]")
{
    App app;
    app.cameras.setDevices({gc::test::testCamera("/dev/video0", "USB Camera")});
    app.run();
    app.cameraStream.frames(1);
    chooseCamera(app);
    app.controller.setCameraOffsetMs(80.0);
    record(app, 2);
    app.cameraStream.frames(3);

    REQUIRE(app.eventually([&] {
        const auto take = app.takes.takes.begin()->second;
        return take.camera && take.camera->firstPosition.has_value();
    }));
    CHECK(onlyTake(app).state == TakeState::Recording); // a crash now would not lose where the video starts
    REQUIRE(app.eventually([&] { return app.videoSink.frames().size() == 3; }));
    app.controller.toggleRecording();
    waitUntilStopped(app);

    const auto take = onlyTake(app);
    REQUIRE(take.camera.has_value());
    CHECK(take.camera->name == "USB Camera");
    CHECK(take.camera->framesWritten == 3);
    CHECK(take.camera->firstPosition == app.videoSink.frames().front().position);
    CHECK(take.offsets.cameraMs == 80.0);
    CHECK(app.videoSink.closes() == 1);

    app.cameraStream.frames(1); // after the take, frames go to the preview only
    CHECK(app.camera().status == CameraStatus::Running);
}

TEST_CASE("The structure cannot change while recording; faders can", "[application][recording]")
{
    App app;
    app.cameras.setDevices({gc::test::testCamera("/dev/video0", "USB Camera")});
    app.run();
    record(app, 1);

    app.controller.openAudioSettings();
    app.controller.openCameraPicker();
    app.controller.selectTrackInput(InputSource::mono(1));
    app.controller.setTrackGainDb(-6.0F);
    CHECK(app.device.settingsShown() == 0);
    CHECK_FALSE(app.camera().picker.open);
    CHECK(app.controller.state().track.input == InputSource::none());
    CHECK(app.controller.state().track.gainDb == -6.0F);

    app.controller.toggleRecording();
    waitUntilStopped(app);
    app.controller.openAudioSettings();
    CHECK(app.device.settingsShown() == 1);
}

TEST_CASE("Losing the audio device ends the take and finalizes what was recorded", "[application][recording]")
{
    App app;
    app.run();
    record(app, 3);
    app.device.loseDevice("unplugged");

    CHECK(recording(app).transport == TransportState::Stopping);
    CHECK_FALSE(app.power.awake);
    waitUntilStopped(app);
    REQUIRE(recording(app).problem.has_value());
    CHECK(recording(app).problem->error.code == gc::ErrorCode::Unavailable);
    CHECK(recording(app).savedTake == takeFolder(app));
    CHECK(onlyTake(app).audioFrames == 3 * blockFrames);
    CHECK(onlyTake(app).state == TakeState::Finalized);

    app.controller.dismissRecordingProblem();
    CHECK_FALSE(recording(app).problem.has_value());
    app.controller.toggleRecording(); // no device: nothing to record
    CHECK(recording(app).transport == TransportState::Stopped);
}

TEST_CASE("Changing the device behind the app's back ends the take", "[application][recording]")
{
    App app;
    app.run();
    record(app, 1);
    app.device.chooseDevice("Other device", "other");
    CHECK(recording(app).transport == TransportState::Stopping);
    waitUntilStopped(app);
    CHECK(recording(app).problem.has_value());
}

TEST_CASE("A take needs free disk space to start, and ends before the disk is full", "[application][recording]")
{
    App app;
    app.run();

    SECTION("too little to start")
    {
        app.freeSpace = 1'000'000;
        app.controller.toggleRecording();
        CHECK(recording(app).transport == TransportState::Stopped);
        REQUIRE(recording(app).problem.has_value());
        CHECK(recording(app).problem->error.code == gc::ErrorCode::ResourceExhausted);
        CHECK_FALSE(std::filesystem::exists(takeFolder(app)));
        CHECK_FALSE(app.power.awake);
    }
    SECTION("unknown free space does not stop a take")
    {
        app.freeSpace = std::nullopt;
        record(app, 1);
        app.timer.fire();
        CHECK(recording(app).transport == TransportState::Recording);
    }
    SECTION("it runs out")
    {
        record(app, 2);
        app.freeSpace = 1'000;
        REQUIRE(app.eventually([&] { return recording(app).transport == TransportState::Stopping; }));
        waitUntilStopped(app);
        CHECK(recording(app).problem->error.code == gc::ErrorCode::ResourceExhausted);
        CHECK(onlyTake(app).state == TakeState::Finalized);
    }
    SECTION("a write fails")
    {
        record(app, 1);
        {
            auto& file = *app.audioFiles.files[1];
            const std::scoped_lock lock{file.mutex};
            file.failAfterFrames = blockFrames;
        }
        runBlocks(app, 2);
        REQUIRE(app.eventually([&] { return recording(app).transport == TransportState::Stopping; }));
        waitUntilStopped(app);
        CHECK(recording(app).problem->error.code == gc::ErrorCode::ResourceExhausted);
    }
}

TEST_CASE("Stopping before any audio arrived leaves no take behind", "[application][recording]")
{
    App app;
    app.run();
    app.controller.toggleRecording();
    app.controller.toggleRecording();
    waitUntilStopped(app);
    CHECK(app.finalizer.runs == 0);
    CHECK_FALSE(std::filesystem::exists(takeFolder(app)));
    CHECK(recording(app).problem.has_value());
}

TEST_CASE("A finalize that does not finish keeps the take", "[application][recording]")
{
    App app;
    app.run();

    SECTION("it fails")
    {
        app.finalizer.failure = gc::Error{.code = gc::ErrorCode::Internal, .message = "bad", .context = "log"};
        record(app, 1);
        app.controller.toggleRecording();
        waitUntilStopped(app);
        CHECK(onlyTake(app).state == TakeState::Failed);
        CHECK(recording(app).problem->error.message == "bad");
    }
    SECTION("ffmpeg is missing: it can be finalized later")
    {
        app.finalizer.failure = gc::Error{.code = gc::ErrorCode::NotFound, .message = "no ffmpeg", .context = {}};
        record(app, 1);
        app.controller.toggleRecording();
        waitUntilStopped(app);
        CHECK(onlyTake(app).state == TakeState::Recorded);
        CHECK(recording(app).problem.has_value());
    }
    SECTION("the player cancels it")
    {
        app.finalizer.steps = 100'000;
        record(app, 1);
        app.controller.toggleRecording();
        runBlocks(app, 1);
        REQUIRE(app.eventually([&] { return app.finalizer.runs == 1; }));
        CHECK(recording(app).videosToMake == 1);
        app.controller.cancelFinalize();
        waitUntilStopped(app);
        CHECK(onlyTake(app).state == TakeState::Recorded);
        CHECK_FALSE(recording(app).problem.has_value());
    }
    CHECK_FALSE(recording(app).savedTake.has_value());
    CHECK(std::filesystem::exists(takeFolder(app)));
}

TEST_CASE("Quitting while recording keeps the take, and the next start offers it", "[application][recording]")
{
    App app;
    app.run();
    record(app, 5);
    app.controller.stop();
    CHECK_FALSE(app.power.awake);
    CHECK(onlyTake(app).state == TakeState::Recorded);
    CHECK(onlyTake(app).audioFrames == 5 * blockFrames);
    CHECK(app.audioFiles.files[1]->completed);

    putStemOnDisk(app);
    app.runAgain();
    REQUIRE(recording(app).unfinishedTake == takeFolder(app));

    SECTION("finalize it")
    {
        app.controller.finalizeUnfinishedTake();
        CHECK(recording(app).videosToMake == 1);
        waitUntilStopped(app);
        CHECK(recording(app).savedTake == takeFolder(app));
        CHECK(onlyTake(app).state == TakeState::Finalized);
    }
    SECTION("keep its files as they are")
    {
        app.controller.keepUnfinishedTake();
        CHECK(onlyTake(app).state == TakeState::Failed);
    }
    CHECK_FALSE(recording(app).unfinishedTake.has_value());
    app.restart();
    CHECK_FALSE(recording(app).unfinishedTake.has_value());
}

TEST_CASE("Sync offsets are limited, remembered and used by the next take", "[application][recording]")
{
    App app;
    app.run();
    app.controller.setInstrumentOffsetMs(-12.5);
    app.controller.setCameraOffsetMs(80.0); // no camera chosen: nothing to correct
    app.controller.setInstrumentOffsetMs(std::numeric_limits<double>::quiet_NaN());
    CHECK(recording(app).instrumentOffsetMs == -12.5);
    CHECK(recording(app).cameraOffsetMs == 0.0);
    CHECK(app.storedSettings().recording.instrumentOffsetMs == -12.5);

    record(app, 1);
    CHECK(onlyTake(app).offsets.instrumentMs == -12.5);
    app.controller.setInstrumentOffsetMs(5'000.0);
    CHECK(recording(app).instrumentOffsetMs == gc::application::maxSyncOffsetMs);
}

TEST_CASE("Takes go to the folder the player chose, also after a restart", "[application][recording]")
{
    App app;
    app.run();
    CHECK(app.controller.state().recording.takesFolder == app.takesFolder.path());
    const gc::test::TemporaryDirectory chosen;
    const auto folder = chosen.path() / std::filesystem::path{u8"tomas \u00f1"};
    const auto text = folder.u8string();
    app.controller.setTakesFolder({text.begin(), text.end()});
    app.restart();
    CHECK(app.controller.state().recording.takesFolder == folder);

    app.controller.toggleRecording();
    REQUIRE(app.controller.state().recording.transport == TransportState::Recording);
    CHECK(std::filesystem::is_directory(folder / takeName));

    app.controller.setTakesFolder({}); // the take that runs stays where it is
    CHECK(app.controller.state().recording.takesFolder == app.takesFolder.path());
}

TEST_CASE("The log says how hard the computer worked during a take", "[application][recording]")
{
    App app;
    app.device.setLoad({.cpuLoad = 0.9, .xruns = 2}); // before the take: not its fault
    app.run();
    app.timer.fire();
    app.device.setLoad({.cpuLoad = 0.1, .xruns = 2});
    record(app, 1);
    app.timer.fire();
    app.device.setLoad({.cpuLoad = 0.42, .xruns = 5});
    app.timer.fire();
    app.device.setLoad({.cpuLoad = 0.2, .xruns = 5});
    app.controller.toggleRecording();
    waitUntilStopped(app);
    CHECK(app.logLinesContaining("3 dropouts, audio load up to 42 %") == 1);
}
