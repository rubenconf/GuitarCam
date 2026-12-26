// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/session/Settings.h"
#include "unit/application/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <functional>
#include <thread>

using gc::application::CameraStatus;
using gc::test::App;

namespace {

const auto webcam = gc::test::testCamera("/dev/video0", "USB Camera");
const auto mjpeg720 = webcam.modes.front(); // 1280×720 30 fps MJPEG

/// Chooses `mode` of the first camera through the picker, as the player does.
void choose(App& app, const gc::video::CameraMode& mode)
{
    app.controller.openCameraPicker();
    app.controller.chooseCameraMode(mode);
}

bool running(App& app)
{
    return app.eventually([&] { return app.camera().status == CameraStatus::Running; });
}

} // namespace

TEST_CASE("Without a chosen camera the camera is off and the connected cameras are listed", "[application][camera]")
{
    App app;
    app.cameras.setDevices({webcam});
    app.run();

    const auto camera = app.camera();
    CHECK(camera.status == CameraStatus::Off);
    REQUIRE(camera.devices.size() == 2); // and the phone
    CHECK(camera.devices.front().name == "USB Camera");
    CHECK_FALSE(camera.picker.open);
    CHECK(app.cameraStream.opens() == 0);
}

TEST_CASE("The picker lists the camera's modes and starts the chosen one", "[application][camera]")
{
    App app;
    app.cameras.setDevices({webcam, gc::test::testCamera("/dev/video2", "Capture Card")});
    app.run();

    app.controller.openCameraPicker();
    auto picker = app.camera().picker;
    REQUIRE(picker.open);
    CHECK(picker.deviceId == "/dev/video0");
    CHECK(picker.modes == gc::video::pickerModes(webcam));
    CHECK(app.cameraStream.opens() == 0); // nothing starts before a mode is chosen

    app.controller.selectCamera("/dev/video2");
    CHECK(app.camera().picker.deviceId == "/dev/video2");
    app.controller.selectCamera("/dev/video0");

    app.controller.chooseCameraMode(mjpeg720);
    CHECK_FALSE(app.camera().picker.open);
    REQUIRE(running(app));
    CHECK(app.cameraStream.openedId() == "/dev/video0");
    CHECK(app.cameraStream.openedMode() == mjpeg720);
    CHECK(app.camera().deviceName == "USB Camera");
    CHECK(app.camera().mode == mjpeg720);

    const auto saved = app.storedSettings().camera;
    REQUIRE(saved.has_value());
    CHECK(saved->id == "/dev/video0");
    CHECK(saved->format == "mjpeg");
    CHECK(saved->width == 1280);
}

TEST_CASE("Running camera frames reach the preview and its frame rate is shown", "[application][camera]")
{
    App app;
    app.cameras.setDevices({webcam});
    app.run();
    choose(app, mjpeg720);
    REQUIRE(running(app));

    app.cameraStream.frames(3);
    gc::video::PreviewFrame shown;
    REQUIRE(app.eventually([&] { return app.preview.take(shown); }));
    CHECK(shown.width > 0);
    CHECK(app.eventually([&] { return app.camera().measuredFps >= 3.0; }));
}

TEST_CASE("The chosen camera and mode are reopened at the next start", "[application][camera]")
{
    App app;
    app.cameras.setDevices({webcam});
    app.run();
    choose(app, webcam.modes[1]);
    REQUIRE(running(app));

    app.restart();

    CHECK_FALSE(app.camera().picker.open);
    REQUIRE(running(app));
    CHECK(app.cameraStream.opens() == 2);
    CHECK(app.cameraStream.openedMode() == webcam.modes[1]);
}

TEST_CASE("Cancelling the picker keeps the running camera", "[application][camera]")
{
    App app;
    app.cameras.setDevices({webcam});
    app.run();
    choose(app, mjpeg720);
    REQUIRE(running(app));

    app.controller.openCameraPicker();
    app.controller.cancelCameraPicker();

    CHECK_FALSE(app.camera().picker.open);
    CHECK(app.camera().status == CameraStatus::Running);
    CHECK(app.cameraStream.opens() == 1);
}

TEST_CASE("A saved camera that is not connected is shown by name and found again with Retry", "[application][camera]")
{
    App app;
    app.cameras.setDevices({webcam});
    app.run();
    choose(app, mjpeg720);
    REQUIRE(running(app));
    app.cameras.setDevices({});

    app.restart();

    CHECK(app.camera().status == CameraStatus::NotFound);
    CHECK(app.camera().deviceName == "USB Camera");
    CHECK(app.logLinesContaining("not connected") == 1);

    app.cameras.setDevices({webcam});
    app.controller.retryCamera();
    CHECK(running(app));
}

TEST_CASE("A saved camera under a new id is the same camera when its name is unique", "[application][camera]")
{
    App app;
    app.cameras.setDevices({webcam});
    app.run();
    choose(app, mjpeg720);
    REQUIRE(running(app));
    app.cameras.setDevices({gc::test::testCamera("/dev/video4", "USB Camera")});

    app.restart();

    REQUIRE(running(app));
    CHECK(app.cameraStream.openedId() == "/dev/video4");
    CHECK(app.storedSettings().camera.value_or(gc::session::CameraSetting{}).id == "/dev/video4");

    SECTION("but not when two cameras have that name")
    {
        app.cameras.setDevices(
            {gc::test::testCamera("/dev/video6", "USB Camera"), gc::test::testCamera("/dev/video8", "USB Camera")});
        app.controller.retryCamera();
        CHECK(app.camera().status == CameraStatus::NotFound);
    }
}

TEST_CASE("A saved mode the camera no longer offers asks for another mode", "[application][camera]")
{
    App app;
    app.cameras.setDevices({webcam});
    app.run();
    choose(app, mjpeg720);
    REQUIRE(running(app));
    auto changed = webcam;
    changed.modes.erase(changed.modes.begin());
    app.cameras.setDevices({changed});

    app.restart();

    CHECK(app.camera().status == CameraStatus::Unsupported);
    CHECK(app.cameraStream.opens() == 1);
}

TEST_CASE("Why a camera could not start is told apart", "[application][camera]")
{
    App app;
    app.cameras.setDevices({webcam});
    app.run();

    const auto check = [&](gc::ErrorCode code, CameraStatus expected) {
        app.cameraStream.failOpen(gc::Error{.code = code, .message = "refused", .context = {}});
        choose(app, mjpeg720);
        CHECK(app.eventually([&] { return app.camera().status == expected; }));
    };
    check(gc::ErrorCode::Unavailable, CameraStatus::Busy);
    check(gc::ErrorCode::PermissionDenied, CameraStatus::Blocked);
    check(gc::ErrorCode::NotFound, CameraStatus::NotFound);
    check(gc::ErrorCode::InvalidArgument, CameraStatus::Unsupported);

    app.cameraStream.failOpen(std::nullopt);
    app.controller.retryCamera();
    CHECK(running(app));
}

TEST_CASE("A camera that stops while running is lost until Retry", "[application][camera]")
{
    App app;
    app.cameras.setDevices({webcam});
    app.run();
    choose(app, mjpeg720);
    REQUIRE(running(app));

    app.cameraStream.failRead(gc::Error{.code = gc::ErrorCode::Unavailable, .message = "unplugged", .context = {}});
    REQUIRE(app.eventually([&] { return app.camera().status == CameraStatus::Lost; }));
    CHECK(app.camera().measuredFps == 0.0);
    CHECK(app.logLinesContaining("unplugged") == 1);

    app.controller.retryCamera();
    CHECK(running(app));
    CHECK(app.cameraStream.opens() == 2);
}

TEST_CASE("Turning the camera off stops it and forgets the choice", "[application][camera]")
{
    App app;
    app.cameras.setDevices({webcam});
    app.run();
    choose(app, mjpeg720);
    REQUIRE(running(app));

    app.controller.turnOffCamera();

    CHECK(app.camera().status == CameraStatus::Off);
    CHECK(app.cameraStream.closes() >= 1);
    CHECK_FALSE(app.storedSettings().camera.has_value());
    app.restart();
    CHECK(app.camera().status == CameraStatus::Off);
    CHECK(app.cameraStream.opens() == 1);
}

TEST_CASE("A camera list that cannot be read leaves only the phone to choose", "[application][camera]")
{
    App app;
    app.cameras.setFailure(gc::Error{.code = gc::ErrorCode::Internal, .message = "no driver", .context = {}});
    app.run();

    app.controller.openCameraPicker();

    REQUIRE(app.camera().devices.size() == 1);
    CHECK(app.camera().picker.open);
    CHECK(app.camera().picker.deviceId == "phone");
    CHECK(app.logLinesContaining("no driver") >= 1);
}
