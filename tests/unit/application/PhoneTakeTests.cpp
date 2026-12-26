// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The phone as the camera, through the running application: the test is the phone.

#include "core/audio/Transport.h"
#include "core/record/TakeFolder.h"
#include "core/record/TakeMetadata.h"
#include "core/video/VideoCapture.h"
#include "unit/application/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <string>

using gc::application::CameraStatus;
using gc::application::RecordingProblem;
using gc::audio::TransportState;
using gc::record::TakeState;
using gc::test::App;
using gc::test::FakePhone;
using gc::video::BatchAnswer;

namespace {

std::int64_t now()
{
    return gc::video::VideoCapture::steadyNanoseconds();
}

void runBlocks(App& app, int count)
{
    for (int i = 0; i < count; ++i) {
        app.device.runBlock(128, now());
    }
}

void choosePhone(App& app)
{
    app.controller.openCameraPicker();
    app.controller.selectCamera("phone");
    app.controller.chooseCameraMode(app.camera().picker.modes.front());
}

/// Chooses the phone and connects one.
FakePhone connected(App& app)
{
    choosePhone(app);
    REQUIRE(app.phoneServer.session != nullptr);
    FakePhone phone{*app.phoneServer.session};
    phone.connect();
    phone.show();
    REQUIRE(app.eventually([&] { return app.camera().status == CameraStatus::Running; }));
    return phone;
}

gc::record::TakeMetadata onlyTake(const App& app)
{
    REQUIRE(app.takes.takes.size() == 1);
    return app.takes.takes.begin()->second;
}

/// Stopped, with every final video made.
bool stopped(App& app)
{
    return app.eventually([&] {
        const auto& recording = app.controller.state().recording;
        return recording.transport == TransportState::Stopped && recording.videosToMake == 0;
    });
}

} // namespace

TEST_CASE("The phone is offered after the cameras, and nothing is served until it is chosen", "[application][phone]")
{
    App app;
    app.cameras.setDevices({gc::test::testCamera("/dev/video0", "USB Camera")});
    app.run();
    REQUIRE(app.camera().devices.size() == 2);
    CHECK(app.camera().devices.back().name == "Phone (Wi-Fi)");
    CHECK(app.phoneServer.starts == 0);
}

TEST_CASE("Choosing the phone shows its page until one connects", "[application][phone]")
{
    App app;
    app.run();
    choosePhone(app);
    CHECK(app.camera().status == CameraStatus::WaitingForPhone);
    REQUIRE(app.camera().phone.has_value());
    CHECK(app.camera().phone->address.url == "https://192.0.2.1/");
    CHECK_FALSE(app.camera().phone->waitingLong);
    for (int tick = 0; tick < 901; ++tick) { // half a minute
        app.timer.fire();
    }
    CHECK(app.camera().phone->waitingLong);

    FakePhone phone{*app.phoneServer.session};
    phone.connect();
    phone.report({.fps = 29.5});
    phone.show();
    REQUIRE(app.eventually([&] { return app.camera().status == CameraStatus::Running; }));
    CHECK(app.camera().phone->name == "Test Phone");
    CHECK(app.camera().measuredFps == 29.5);
    CHECK(app.camera().mode->width == 1080); // held upright
    CHECK(app.camera().mode->height == 1920);
    gc::video::PreviewFrame shown;
    CHECK(app.eventually([&] { return app.preview.take(shown); }));
    CHECK(app.logLinesContaining("192.0.2.1") == 0); // the address is also the key

    app.controller.turnOffCamera();
    CHECK(app.camera().status == CameraStatus::Off);
    CHECK_FALSE(app.camera().phone.has_value());
    CHECK(app.phoneServer.session == nullptr);
}

TEST_CASE("The phone is the camera again at the next start", "[application][phone]")
{
    App app;
    app.run();
    choosePhone(app);
    CHECK(app.storedSettings().camera->format == "h264");
    app.restart();
    CHECK(app.camera().status == CameraStatus::WaitingForPhone);
    CHECK(app.phoneServer.starts == 2);
}

TEST_CASE("A phone chosen when there were sizes to choose is still the camera", "[application][phone]")
{
    App app;
    app.run();
    choosePhone(app);
    app.controller.stop();
    auto settings = app.storedSettings();
    settings.camera->width = 1920;
    settings.camera->height = 1080;
    settings.camera->fpsNumerator = 30;
    REQUIRE(app.store.save(gc::session::Settings::documentName, gc::session::toDocument(settings)).has_value());
    app.runAgain();
    CHECK(app.camera().status == CameraStatus::WaitingForPhone);
}

TEST_CASE("A phone page that cannot be opened says why", "[application][phone]")
{
    App app;
    app.run();
    app.phoneServer.failure =
        gc::Error{.code = gc::ErrorCode::FailedPrecondition, .message = "no network", .context = {}};
    choosePhone(app);
    CHECK(app.camera().status == CameraStatus::NoNetwork);
    app.phoneServer.failure = gc::Error{.code = gc::ErrorCode::Unavailable, .message = "refused", .context = {}};
    app.controller.retryCamera();
    CHECK(app.camera().status == CameraStatus::PhonePageFailed);
    app.phoneServer.failure.reset();
    app.controller.retryCamera();
    CHECK(app.camera().status == CameraStatus::WaitingForPhone);
}

TEST_CASE("A take waits for the video the phone still has", "[application][phone][recording]")
{
    App app;
    app.run();
    auto phone = connected(app);
    app.controller.toggleRecording();
    REQUIRE(app.controller.state().recording.transport == TransportState::Recording);
    const auto order = phone.order().value();
    REQUIRE(order.take == 1);
    runBlocks(app, 4);
    const auto start = FakePhone::toHost(order.fromUs);
    CHECK(phone.send(1, 0, {start - 400'000'000, start + 1'000'000}, false) == BatchAnswer::Stored);
    REQUIRE(app.eventually([&] { return onlyTake(app).camera->firstPosition.has_value(); }));
    CHECK(onlyTake(app).camera->firstPosition.value() < 0);

    app.controller.toggleRecording();
    runBlocks(app, 1);
    phone.report({.fps = 30.0, .waitingSeconds = 2.5});
    REQUIRE(app.eventually([&] { return app.controller.state().recording.receivingSeconds == 2.5; }));
    CHECK(app.finalizer.runs == 0);
    REQUIRE(phone.order()->untilUs.has_value());

    CHECK(phone.send(1, 1, {start + 40'000'000}, true) == BatchAnswer::Stored);
    REQUIRE(stopped(app));
    const auto take = onlyTake(app);
    CHECK(take.state == TakeState::Finalized);
    CHECK(take.camera->framesWritten == 3);
    CHECK(take.camera->format.coding == gc::record::VideoCoding::H264);
    CHECK(take.camera->format.height == 1920);
    CHECK_FALSE(app.controller.state().recording.problem.has_value());
    CHECK(app.finalizer.runs == 1);
}

TEST_CASE("Frames the phone lost are shown only when the picture would show it", "[application][phone][recording]")
{
    App app;
    app.run();
    auto phone = connected(app);
    app.controller.toggleRecording();
    runBlocks(app, 1);
    const auto lost = [&] {
        app.timer.fire();
        return app.controller.state().recording.droppedVideoFrames;
    };

    phone.report({.fps = 30.0, .skippedFrames = 1}); // held a frame longer: nobody sees it
    CHECK(lost() == 0);
    phone.report({.fps = 30.0, .skippedFrames = 40}); // a jerky picture
    CHECK(app.eventually([&] { return lost() == 40; }));
}

TEST_CASE("A phone that only has images records them", "[application][phone][recording]")
{
    App app;
    app.run();
    choosePhone(app);
    FakePhone phone{*app.phoneServer.session};
    phone.connect(false);
    REQUIRE(app.eventually([&] { return app.camera().status == CameraStatus::Running; }));
    CHECK_FALSE(app.camera().phone->compressesVideo);
    app.controller.toggleRecording();
    runBlocks(app, 1);
    CHECK(onlyTake(app).camera->format.coding == gc::record::VideoCoding::Mjpeg);
}

TEST_CASE("A phone that goes away leaves a take with what had arrived", "[application][phone][recording]")
{
    App app;
    app.run();
    auto phone = connected(app);
    app.controller.toggleRecording();
    runBlocks(app, 4);
    CHECK(phone.send(1, 0, {now()}, false) == BatchAnswer::Stored);

    SECTION("its page is opened again: the rest is lost, the sound goes on")
    {
        FakePhone again{*app.phoneServer.session, "page-2"};
        again.connect();
        app.timer.fire();
        CHECK(app.controller.state().recording.transport == TransportState::Recording);
        runBlocks(app, 4);
        app.controller.toggleRecording();
        runBlocks(app, 1);
        REQUIRE(stopped(app));
        REQUIRE(app.controller.state().recording.problem.has_value());
        CHECK(app.controller.state().recording.problem->kind == RecordingProblem::Kind::VideoCutShort);
        CHECK(onlyTake(app).audioFrames == 8 * 128);
        CHECK(app.controller.state().recording.savedTake.has_value());
    }
    SECTION("the player does not want to wait for it")
    {
        app.controller.toggleRecording();
        runBlocks(app, 1);
        app.timer.fire();
        CHECK(app.controller.state().recording.receivingSeconds.has_value());
        app.controller.cancelFinalize();
        REQUIRE(stopped(app));
        CHECK_FALSE(app.controller.state().recording.problem.has_value());
    }
    SECTION("another camera is chosen while it sends")
    {
        app.controller.toggleRecording();
        runBlocks(app, 1);
        app.controller.turnOffCamera();
        REQUIRE(stopped(app));
    }
    SECTION("the application quits")
    {
        app.controller.stop();
        CHECK(onlyTake(app).state == TakeState::Recorded);
        REQUIRE(onlyTake(app).camera->firstPosition.has_value());
        const auto folder = app.takes.takes.begin()->first;
        std::ofstream{folder / gc::record::take_files::processedStem} << "wav";
        std::ofstream{folder / gc::record::take_files::video} << "mkv";
        app.runAgain(); // it offers to finish the take with what had arrived
        REQUIRE(app.controller.state().recording.unfinishedTake == folder);
        app.controller.finalizeUnfinishedTake();
        REQUIRE(stopped(app));
    }
    CHECK(onlyTake(app).state == TakeState::Finalized);
    CHECK(onlyTake(app).camera->framesWritten == 1);
}
