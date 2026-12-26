// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The camera panel and the mode picker: texts, every control's intent, keyboard, no preselection, and the
// preview drawn from the frame buffer.

#include "adapters/juce/ui/CameraModePicker.h"
#include "adapters/juce/ui/CameraText.h"
#include "adapters/juce/ui/VideoView.h"
#include "core/video/FrameBuffer.h"
#include "integration/juce_ui/RecordingActions.h"
#include "support/FakeCameraCatalog.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <catch2/catch_test_macros.hpp>

using gc::adapters::utf8;
using gc::application::CameraState;
using gc::application::CameraStatus;
using gc::test::RecordingActions;

namespace {

/// What a click does, without the message loop JUCE posts clicks through.
void click(juce::Component* component)
{
    auto* button = dynamic_cast<juce::Button*>(component);
    REQUIRE(button != nullptr);
    REQUIRE(button->isEnabled());
    button->onClick();
}

const auto camera = gc::test::testCamera("cam", "USB Camera");

CameraState withStatus(CameraStatus status)
{
    return {.status = status,
        .deviceName = camera.name,
        .mode = camera.modes.front(),
        .measuredFps = status == CameraStatus::Running ? 30.0 : 0.0,
        .devices = {{.id = camera.id, .name = camera.name}},
        .picker = {}};
}

gc::application::AppState stateOf(CameraState cameraState)
{
    gc::application::AppState state;
    state.camera = std::move(cameraState);
    return state;
}

CameraState pickerOpen()
{
    auto state = withStatus(CameraStatus::Off);
    state.devices.push_back({.id = "card", .name = "Capture Card"});
    state.picker = {.open = true, .deviceId = camera.id, .modes = gc::video::pickerModes(camera)};
    return state;
}

} // namespace

TEST_CASE("Advice over the picture is told once, calmly, and never blinks", "[juce_ui][camera]")
{
    gc::adapters::CameraAdvice advice;
    auto running = withStatus(CameraStatus::Running);
    auto slow = running;
    slow.measuredFps = 10.0;
    CHECK(advice.next(slow, 0.0).text.isEmpty());    // not at the first slow moment
    CHECK(advice.next(running, 1.0).text.isEmpty()); // a camera hovering around the limit says nothing
    CHECK(advice.next(slow, 2.0).text.isEmpty());
    CHECK(advice.next(slow, 4.0).text.isEmpty());
    CHECK(advice.next(slow, 5.0).text.contains("light"));    // slow for 3 s: told
    CHECK(advice.next(running, 8.0).text.contains("light")); // and kept for a while, even if it recovers
    CHECK(advice.next(slow, 16.0).text.isEmpty());           // then quiet,
    CHECK(advice.next(slow, 100.0).text.isEmpty());          // and not told again
    CHECK(advice.next(withStatus(CameraStatus::Off), 101.0).text.isEmpty());
    CHECK(advice.next(slow, 102.0).text.isEmpty()); // another camera run: once more, after the wait
    CHECK(advice.next(slow, 105.0).text.contains("light"));
}

TEST_CASE("Modes and frame rates are written the way players read them", "[juce_ui][camera]")
{
    CHECK(gc::adapters::describeMode(camera.modes.front()) == utf8("1280 \xc3\x97 720 \xc2\xb7 30 fps \xc2\xb7 MJPEG"));
    CHECK(gc::adapters::describeFps(30000.0 / 1001.0) == "29.97");
    CHECK(gc::adapters::describeFps(7.5) == "7.5");
    CHECK(gc::adapters::describeFps(60.0) == "60");

    auto running = withStatus(CameraStatus::Running);
    CHECK(gc::adapters::describeSize(camera.modes.front()) == utf8("1280 \xc3\x97 720"));
    CHECK(gc::adapters::describeOverlay(running).text.isEmpty()); // no numbers, only advice
    CHECK_FALSE(gc::adapters::describeOverlay(running).slow);
    running.measuredFps = 17.24;
    const auto slow = gc::adapters::describeOverlay(running);
    CHECK(slow.slow);
    CHECK(slow.text.contains("light"));
    running.phone =
        gc::application::PhoneState{.address = {}, .waitingLong = false, .name = "Phone", .compressesVideo = false};
    CHECK(gc::adapters::describeOverlay(running).text.contains("lower quality"));
}

TEST_CASE("Every camera problem says what happened and what to do", "[juce_ui][camera]")
{
    for (const auto status : {CameraStatus::NotFound, CameraStatus::Busy, CameraStatus::Blocked, CameraStatus::Lost,
             CameraStatus::NoNetwork, CameraStatus::PhonePageFailed}) {
        const auto message = gc::adapters::describeCamera(withStatus(status));
        CHECK(message.heading.isNotEmpty());
        CHECK(message.message.contains("Retry"));
        CHECK(message.offerRetry);
    }
    CHECK(gc::adapters::describeCamera(withStatus(CameraStatus::NotFound)).message.contains("USB Camera"));
    CHECK(gc::adapters::describeCamera(withStatus(CameraStatus::Busy)).message.contains("privacy"));
    CHECK_FALSE(gc::adapters::describeCamera(withStatus(CameraStatus::Unsupported)).offerRetry);
    CHECK(gc::adapters::describeCamera(withStatus(CameraStatus::Running)).heading.isEmpty());
}

TEST_CASE("The camera panel offers the actions its state allows", "[juce_ui][camera]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::video::FrameBuffer preview;
    gc::adapters::VideoView view{actions, preview};
    view.setBounds(0, 0, 760, 440);

    view.show(stateOf(CameraState{}));
    CHECK(view.messageText().startsWith("No camera"));
    CHECK_FALSE(view.findChildWithID("turnOffCamera")->isVisible());
    CHECK_FALSE(view.findChildWithID("retryCamera")->isVisible());
    click(view.findChildWithID("chooseCamera"));
    CHECK(actions.intents.back() == "openCameraPicker");

    view.show(stateOf(withStatus(CameraStatus::Lost)));
    CHECK(view.messageText().startsWith("Camera disconnected"));
    REQUIRE(view.findChildWithID("retryCamera")->isVisible());
    click(view.findChildWithID("retryCamera"));
    CHECK(actions.intents.back() == "retryCamera");
    REQUIRE(view.findChildWithID("turnOffCamera")->isVisible());
    click(view.findChildWithID("turnOffCamera"));
    CHECK(actions.intents.back() == "turnOffCamera");
}

TEST_CASE("A low camera panel keeps its message and Retry inside the screen", "[juce_ui][camera]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::video::FrameBuffer preview;
    gc::adapters::VideoView view{actions, preview};
    view.setBounds(0, 0, 1164, 170); // what two banners leave at the smallest window size
    view.show(stateOf(withStatus(CameraStatus::Lost)));

    CHECK(view.findChildWithID("cameraMessage")->getY() >= 0);
    CHECK(view.findChildWithID("retryCamera")->getBottom() <= view.findChildWithID("chooseCamera")->getY());
}

TEST_CASE("While no phone has come, the panel shows the code and what to do", "[juce_ui][camera][phone]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::video::FrameBuffer preview;
    gc::adapters::VideoView view{actions, preview};
    auto state = withStatus(CameraStatus::WaitingForPhone);
    state.phone = gc::application::PhoneState{
        .address = {.url = "https://192.0.2.1/", .code = {.size = 2, .dark = {true, false, false, true}}},
        .waitingLong = false,
        .name = {}};
    auto* code = view.findChildWithID("phoneCode");
    REQUIRE(code != nullptr);
    CHECK_FALSE(code->isVisible());
    CHECK(code->getTitle().isNotEmpty());

    for (const int height : {640, 170}) {
        view.setBounds(0, 0, 1164, height);
        view.show(stateOf(state));
        CHECK(view.messageText().startsWith("Scan this code"));
        REQUIRE(code->isVisible());
        CHECK(code->getWidth() >= 100);
        CHECK(code->getBottom() <= view.findChildWithID("chooseCamera")->getY());
        CHECK(code->getRight() < view.findChildWithID("cameraMessage")->getX());
        const auto picture = code->createComponentSnapshot(code->getLocalBounds());
        CHECK(picture.getPixelAt(code->getWidth() / 2 - 3, code->getHeight() / 2 - 3) == juce::Colours::black);
        CHECK(picture.getPixelAt(code->getWidth() / 2 + 3, code->getHeight() / 2 - 3) == juce::Colours::white);
    }
    state.phone->waitingLong = true;
    view.show(stateOf(state));
    CHECK(view.messageText().contains("firewall"));
    view.show(stateOf(withStatus(CameraStatus::Running)));
    CHECK_FALSE(code->isVisible());
}

TEST_CASE("The camera panel draws the newest preview frame while running", "[juce_ui][camera]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::video::FrameBuffer preview;
    gc::adapters::VideoView view{actions, preview};
    view.setBounds(0, 0, 760, 440);
    CHECK(preview.viewWidth() > 600); // the panel says how large it draws, so frames are decoded no larger
    CHECK(preview.viewHeight() > 300);

    gc::video::PreviewFrame frame{.width = 4, .height = 2, .pixels = {}, .number = 1};
    frame.pixels.assign(std::size_t{4} * 2 * 4, 0x7F);
    preview.publish(frame);

    view.show(stateOf(withStatus(CameraStatus::Opening)));
    view.refreshPicture();
    CHECK_FALSE(view.showsPicture()); // not before the camera runs

    view.show(stateOf(withStatus(CameraStatus::Running)));
    view.refreshPicture();
    CHECK(view.showsPicture());
    CHECK(view.messageText().isEmpty());
    CHECK(view.overlayText().isEmpty()); // no numbers over the picture

    view.show(stateOf(withStatus(CameraStatus::Lost)));
    CHECK_FALSE(view.showsPicture()); // a lost camera never leaves its last frame on screen
}

TEST_CASE("With the phone there is nothing to choose", "[juce_ui][camera][phone]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::CameraModePicker picker{actions};
    auto state = pickerOpen();
    state.devices.push_back({.id = gc::application::phoneCameraId, .name = "Phone (Wi-Fi)"});
    state.picker.deviceId = gc::application::phoneCameraId;
    state.picker.modes.resize(1);
    picker.show(state);

    CHECK(picker.rowNames() == juce::StringArray{"All your phone gives: smooth first, at its largest picture"});
    CHECK(picker.findChildWithID("use")->isEnabled());
}

TEST_CASE("The mode picker lists modes grouped by size with nothing preselected", "[juce_ui][camera]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::CameraModePicker picker{actions};
    picker.show(pickerOpen());

    const auto rows = picker.rowNames();
    REQUIRE(rows.size() == 6);
    CHECK(rows[0] == utf8("1280 \xc3\x97 720 \xc2\xb7 30 fps \xc2\xb7 MJPEG"));
    CHECK(rows[1] == utf8("1280 \xc3\x97 720 \xc2\xb7 10 fps \xc2\xb7 YUYV"));
    auto* list = dynamic_cast<juce::ListBox*>(picker.findChildWithID("modes"));
    REQUIRE(list != nullptr);
    CHECK(list->getSelectedRow() < 0);
    CHECK_FALSE(picker.findChildWithID("use")->isEnabled());

    auto* cameraBox = dynamic_cast<juce::ComboBox*>(picker.findChildWithID("camera"));
    REQUIRE(cameraBox != nullptr);
    CHECK(cameraBox->getNumItems() == 2);
    CHECK(cameraBox->getText() == "USB Camera");
}

TEST_CASE("The mode picker sends the chosen camera and mode, Enter uses it, Escape cancels", "[juce_ui][camera]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::CameraModePicker picker{actions};
    picker.setBounds(0, 0, 560, 560);
    picker.show(pickerOpen());

    auto* cameraBox = dynamic_cast<juce::ComboBox*>(picker.findChildWithID("camera"));
    REQUIRE(cameraBox != nullptr);
    cameraBox->setSelectedItemIndex(1, juce::sendNotificationSync);
    CHECK(actions.intents.back() == "selectCamera card");

    auto* list = dynamic_cast<juce::ListBox*>(picker.findChildWithID("modes"));
    REQUIRE(list != nullptr);
    list->selectRow(2);
    REQUIRE(picker.findChildWithID("use")->isEnabled());
    CHECK(list->keyPressed(juce::KeyPress{juce::KeyPress::returnKey}));
    CHECK(actions.intents.back() == "chooseCameraMode 640x480 MJPG");

    click(picker.findChildWithID("use"));
    CHECK(actions.intents.back() == "chooseCameraMode 640x480 MJPG");

    CHECK(picker.keyPressed(juce::KeyPress{juce::KeyPress::escapeKey}));
    CHECK(actions.intents.back() == "cancelCameraPicker");
    click(picker.findChildWithID("cancel"));
    CHECK(actions.intents.back() == "cancelCameraPicker");
    click(picker.findChildWithID("refresh"));
    CHECK(actions.intents.back() == "openCameraPicker");

    SECTION("another camera's modes clear the selection")
    {
        auto other = pickerOpen();
        other.picker.deviceId = "card";
        other.picker.modes.pop_back();
        picker.show(other);
        CHECK(list->getSelectedRow() < 0);
        CHECK_FALSE(picker.findChildWithID("use")->isEnabled());
    }
}
