// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Track, monitor, meters, hint and session through the AppController.

#include "core/audio/InputSource.h"
#include "core/session/Session.h"
#include "unit/application/AppHarness.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>

using Catch::Matchers::WithinAbs;
using gc::audio::InputSource;
using gc::test::App;

namespace {

gc::session::Session storedSession(App& app)
{
    const auto document = app.store.load(gc::session::Session::documentName);
    REQUIRE(document.has_value());
    const auto session = gc::session::sessionFromDocument(*document);
    REQUIRE(session.has_value());
    return session.value_or(gc::session::Session{});
}

/// Plays one block with input 1 = `level` through the running device.
void play(App& app, float level)
{
    std::ranges::fill(app.device.input(0), level);
    app.device.runBlock(128);
}

} // namespace

TEST_CASE("A first start has no input, unity gains and the direct-monitor hint", "[application][track]")
{
    App app;
    app.run();

    const auto state = app.controller.state();
    CHECK(state.track.input == InputSource::none());
    CHECK(state.track.gainDb == 0.0F);
    CHECK_FALSE(state.track.muted);
    CHECK(state.monitor.gainDb == 0.0F);
    CHECK(state.monitor.outputs == gc::audio::OutputPair{.left = 0, .right = 1});
    CHECK(state.showDirectMonitorHint);
}

TEST_CASE("The chosen input reaches the engine and the state", "[application][track]")
{
    App app;
    app.run();

    app.controller.selectTrackInput(InputSource::mono(0));
    play(app, 0.5F);

    CHECK(app.controller.state().track.input == InputSource::mono(0));
    CHECK(app.device.output(0).front() == 0.5F);
}

TEST_CASE("Track and monitor gains are applied in dB", "[application][track]")
{
    App app;
    app.run();
    app.controller.selectTrackInput(InputSource::mono(0));

    app.controller.setTrackGainDb(-6.0F);
    app.controller.setMonitorGainDb(-6.0F);
    for (int i = 0; i < 20; ++i) { // past the 20 ms ramps
        play(app, 1.0F);
    }

    CHECK_THAT(app.device.output(0).front(), WithinAbs(0.2512, 1e-3));
    CHECK(app.controller.state().track.gainDb == -6.0F);
    CHECK(app.controller.state().monitor.gainDb == -6.0F);
}

TEST_CASE("Mute and the monitor output pair reach the engine", "[application][track]")
{
    App app;
    app.run();
    app.controller.selectTrackInput(InputSource::mono(0));

    app.controller.selectMonitorOutputs({.left = 1, .right = 1});
    app.controller.setTrackMuted(true);
    for (int i = 0; i < 20; ++i) {
        play(app, 1.0F);
    }

    CHECK(app.controller.state().track.muted);
    CHECK(app.device.output(0).front() == 0.0F);
    CHECK(app.device.output(1).front() == 0.0F);
}

TEST_CASE("The meter follows the track level at each refresh", "[application][meter]")
{
    App app;
    app.run();
    app.controller.selectTrackInput(InputSource::mono(0));

    play(app, 0.5F);
    app.timer.fire();

    CHECK(app.timer.interval() == gc::application::AppController::refreshInterval);
    CHECK_THAT(app.controller.state().track.meterLeft.levelDb, WithinAbs(-6.02, 0.01));
    CHECK_THAT(app.controller.state().track.meterRight.levelDb, WithinAbs(-6.02, 0.01));
    CHECK(app.observer.states.back().track.meterLeft == app.controller.state().track.meterLeft);
}

TEST_CASE("Each refresh reads the device telemetry", "[application][meter]")
{
    App app;
    app.run();

    app.timer.fire();

    CHECK(app.controller.state().audio.telemetry.xruns == app.device.telemetry().xruns);
}

TEST_CASE("The direct-monitor hint, once dismissed, never shows again", "[application][hint]")
{
    App app;
    app.run();

    app.controller.dismissDirectMonitorHint();

    CHECK_FALSE(app.controller.state().showDirectMonitorHint);
    CHECK(app.storedSettings().directMonitorHintDismissed);
}

TEST_CASE("Session changes are saved after a quiet second", "[application][session]")
{
    App app;
    app.run();

    app.controller.selectTrackInput(InputSource::stereo(0, 1));
    app.controller.setTrackGainDb(-3.5F);
    app.timer.fire(gc::application::AppController::sessionSaveDelayTicks - 1);
    CHECK_FALSE(app.store.load(gc::session::Session::documentName).has_value());

    app.timer.fire();

    const auto session = storedSession(app);
    CHECK(session.track.input == "stereo 0 1");
    CHECK(session.track.gainDb == -3.5F);
}

TEST_CASE("Unsaved session changes are saved when the app stops", "[application][session]")
{
    App app;
    app.run();
    app.controller.setMonitorGainDb(-12.0F);

    app.controller.stop();

    CHECK(storedSession(app).monitor.gainDb == -12.0F);
    CHECK_FALSE(app.timer.running());
}

TEST_CASE("The stored session is restored and applied at start", "[application][session]")
{
    App app;
    const gc::session::Session saved{.track = {.input = "mono 1", .gainDb = -6.0F, .muted = false, .plugins = {}},
        .backing = {},
        .monitor = {.gainDb = 0.0F, .outputLeft = 1, .outputRight = 0}};
    REQUIRE(app.store.save(gc::session::Session::documentName, gc::session::toDocument(saved)).has_value());

    app.run();
    std::ranges::fill(app.device.input(1), 1.0F);
    for (int i = 0; i < 3; ++i) {
        app.device.runBlock(128);
    }

    const auto state = app.controller.state();
    CHECK(state.track.input == InputSource::mono(1));
    CHECK(state.track.gainDb == -6.0F);
    CHECK(state.monitor.outputs == gc::audio::OutputPair{.left = 1, .right = 0});
    CHECK_THAT(app.device.output(0).front(), WithinAbs(0.5012, 1e-3)); // no ramp from unity at start
}
