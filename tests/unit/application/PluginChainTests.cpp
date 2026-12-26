// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The plugin chain through the AppController: scan, browse, add, remove, move, bypass, editors, session, missing
// plugins, safe mode and state capture.

#include "core/application/PluginChain.h"

#include "core/application/CatalogDocument.h"
#include "core/base/Base64.h"
#include "core/session/Session.h"
#include "support/FakePluginHost.h"
#include "unit/application/AppHarness.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

using gc::test::App;
using gc::test::fakePlugin;

namespace {

gc::session::Session storedSession(App& app)
{
    const auto document = app.store.load(gc::session::Session::documentName);
    REQUIRE(document.has_value());
    const auto session = gc::session::sessionFromDocument(*document);
    REQUIRE(session.has_value());
    return session.value_or(gc::session::Session{});
}

std::vector<std::string> slotNames(const App& app)
{
    std::vector<std::string> names;
    for (const auto& slot : app.controller.state().track.plugins) {
        names.push_back(slot.name);
    }
    return names;
}

/// Scans and finds `names` (effects); returns once the catalogue knows them.
void scanFinding(App& app, const std::vector<std::string>& names)
{
    app.controller.scanPlugins();
    gc::plugins::ScanResult result;
    for (const auto& name : names) {
        result.found.push_back(fakePlugin(name));
    }
    app.pluginHost.finishScan(std::move(result));
}

/// Waits until the plugins restored at the start have their settings and are heard.
void waitForPlugins(App& app)
{
    app.timer.fire(gc::application::AppController::pluginStartTicks);
}

/// What the chain does to the instrument: each fake plugin that is on halves it. The engine warms new plugins up
/// with silent blocks before they are heard and volume changes are smoothed, so some blocks are played first.
float chainGain(App& app)
{
    app.controller.selectTrackInput(gc::audio::InputSource::mono(0));
    std::ranges::fill(app.device.input(0), 1.0F);
    for (int block = 0; block < 16; ++block) {
        app.device.runBlock(128);
    }
    return app.device.output(0).back();
}

std::vector<std::byte> bytes(std::initializer_list<int> values)
{
    std::vector<std::byte> result;
    for (const int value : values) {
        result.push_back(static_cast<std::byte>(value));
    }
    return result;
}

} // namespace

TEST_CASE("A scan reports progress, fills the catalogue and is stored", "[application][plugins]")
{
    App app;
    app.run();
    CHECK(app.controller.state().pluginBrowser.knownCount == 0);

    app.controller.scanPlugins();
    CHECK(app.controller.state().pluginBrowser.scanning);
    app.pluginHost.progress({.done = 1, .total = 3, .current = "/plugins/Amp.vst3"});
    const auto browsing = app.controller.state().pluginBrowser;
    CHECK(browsing.scanDone == 1);
    CHECK(browsing.scanTotal == 3);
    CHECK(browsing.scanCurrent == "/plugins/Amp.vst3");

    gc::plugins::ScanResult result;
    result.found = {fakePlugin("Delay"), fakePlugin("Amp")};
    result.failedFiles = {"/plugins/Broken.vst3"};
    app.pluginHost.finishScan(std::move(result));

    const auto browser = app.controller.state().pluginBrowser;
    CHECK_FALSE(browser.scanning);
    CHECK(browser.knownCount == 2);
    CHECK(browser.failedCount == 1);
    REQUIRE(browser.results.size() == 2);
    CHECK(browser.results[0].name == "Amp"); // sorted by name
    CHECK(browser.results[1].name == "Delay");

    const auto stored = app.store.load(gc::application::catalogDocumentName);
    REQUIRE(stored.has_value());
    const auto catalog = gc::application::catalogFromDocument(stored.value());
    REQUIRE(catalog.has_value());
    CHECK(catalog.value().plugins.size() == 2);

    SECTION("a rescan skips the files that failed")
    {
        app.controller.scanPlugins();
        CHECK(app.pluginHost.skipped() == std::vector<std::string>{"/plugins/Broken.vst3"});
    }
    SECTION("searching narrows the list")
    {
        app.controller.setPluginSearch("del");
        const auto results = app.controller.state().pluginBrowser.results;
        REQUIRE(results.size() == 1);
        CHECK(results[0].name == "Delay");
    }
}

TEST_CASE("A scan that cannot run is a plugin problem", "[application][plugins]")
{
    App app;
    app.run();
    app.controller.scanPlugins();
    gc::plugins::ScanResult result;
    result.error = gc::Error{.code = gc::ErrorCode::Unavailable, .message = "scanner did not start", .context = {}};
    app.pluginHost.finishScan(std::move(result));

    const auto problem = app.controller.state().pluginProblem;
    REQUIRE(problem.has_value());
    CHECK(problem.value().message == "scanner did not start");
    app.controller.dismissPluginProblem();
    CHECK_FALSE(app.controller.state().pluginProblem.has_value());
}

TEST_CASE("Stopping a scan ends it without changing the catalogue", "[application][plugins]")
{
    App app;
    app.run();
    app.controller.scanPlugins();
    app.controller.cancelPluginScan();
    CHECK_FALSE(app.pluginHost.scanning());
    CHECK_FALSE(app.controller.state().pluginBrowser.scanning);
    CHECK(app.controller.state().pluginBrowser.knownCount == 0);
}

TEST_CASE("Plugins are added, reordered, bypassed and removed, and the engine follows", "[application][plugins]")
{
    App app;
    app.run();
    scanFinding(app, {"Amp", "Delay", "Reverb"});
    app.controller.addPlugin(fakePlugin("Amp").id);
    app.controller.addPlugin(fakePlugin("Delay").id);
    app.controller.addPlugin(fakePlugin("Reverb").id);
    CHECK(slotNames(app) == std::vector<std::string>{"Amp", "Delay", "Reverb"});
    CHECK(chainGain(app) == 0.125F);
    CHECK(app.controller.state().track.pluginLatencyFrames == 3 * 64);
    app.timer.fire(gc::application::AppController::sessionSaveDelayTicks + 1);
    CHECK(storedSession(app).track.plugins.size() == 3);

    app.controller.movePlugin(2, 0);
    CHECK(slotNames(app) == std::vector<std::string>{"Reverb", "Amp", "Delay"});
    app.controller.movePlugin(0, 2);
    CHECK(slotNames(app) == std::vector<std::string>{"Amp", "Delay", "Reverb"});

    app.controller.setPluginBypassed(1, true);
    CHECK(app.controller.state().track.plugins[1].bypassed);
    CHECK(app.controller.state().track.pluginLatencyFrames == 2 * 64); // a bypassed plugin adds no delay

    app.controller.removePlugin(0);
    CHECK(slotNames(app) == std::vector<std::string>{"Delay", "Reverb"});
    CHECK(chainGain(app) == 0.5F); // Delay is bypassed

    app.timer.fire(gc::application::AppController::sessionSaveDelayTicks + 1);
    const auto stored = storedSession(app).track.plugins;
    REQUIRE(stored.size() == 2);
    CHECK(stored[0].name == "Delay");
    CHECK(stored[0].bypassed);
    CHECK(stored[1].name == "Reverb");
}

TEST_CASE("A plugin that cannot be loaded is a plugin problem and changes nothing", "[application][plugins]")
{
    App app;
    app.run();
    scanFinding(app, {"Amp"});
    app.pluginHost.setMissing({fakePlugin("Amp").id});
    app.controller.addPlugin(fakePlugin("Amp").id);
    CHECK(app.controller.state().track.plugins.empty());
    CHECK(app.controller.state().pluginProblem.has_value());

    app.controller.dismissPluginProblem();
    app.controller.addPlugin("not-in-the-catalogue");
    CHECK(app.controller.state().pluginProblem.has_value());
}

TEST_CASE("Adding from a file scans it and adds its effect", "[application][plugins]")
{
    App app;
    app.run();
    app.controller.addPluginFromFile("/elsewhere/Fuzz.vst3");
    CHECK(app.pluginHost.scannedFile() == "/elsewhere/Fuzz.vst3");
    CHECK(app.controller.state().pluginBrowser.scanning);

    SECTION("an effect is added and remembered")
    {
        gc::plugins::ScanResult result;
        result.found = {fakePlugin("Fuzz")};
        app.pluginHost.finishScan(std::move(result));
        CHECK(slotNames(app) == std::vector<std::string>{"Fuzz"});
        CHECK(app.controller.state().pluginBrowser.knownCount == 1);
    }
    SECTION("a file with no effect is a plugin problem")
    {
        auto synth = fakePlugin("Synth");
        synth.instrument = true;
        gc::plugins::ScanResult result;
        result.found = {synth};
        app.pluginHost.finishScan(std::move(result));
        CHECK(app.controller.state().track.plugins.empty());
        CHECK(app.controller.state().pluginProblem.has_value());
    }
}

TEST_CASE("The chain comes back after a restart with each plugin's settings", "[application][plugins][session]")
{
    App app;
    app.run();
    scanFinding(app, {"Amp", "Delay"});
    app.controller.addPlugin(fakePlugin("Amp").id);
    app.controller.addPlugin(fakePlugin("Delay").id);
    app.controller.setPluginBypassed(1, true);
    app.pluginHost.created()[0]->restoreState(bytes({9, 8, 7})); // the player turns a knob
    app.restart();
    waitForPlugins(app);

    CHECK(slotNames(app) == std::vector<std::string>{"Amp", "Delay"});
    CHECK_FALSE(app.controller.state().track.plugins[0].bypassed);
    CHECK(app.controller.state().track.plugins[1].bypassed);
    const auto& created = app.pluginHost.created();
    REQUIRE(created.size() == 4);
    CHECK(created[2]->state() == bytes({9, 8, 7}));
    CHECK_FALSE(app.controller.state().safeMode);
}

TEST_CASE("A plugin that is no longer installed stays as a missing slot and keeps its settings",
    "[application][plugins][session]")
{
    App app;
    app.run();
    scanFinding(app, {"Amp", "Delay"});
    app.controller.addPlugin(fakePlugin("Amp").id);
    app.controller.addPlugin(fakePlugin("Delay").id);
    app.pluginHost.created()[0]->restoreState(bytes({4, 4}));
    app.controller.stop();

    app.pluginHost.setMissing({fakePlugin("Amp").id});
    app.runAgain();
    const auto slots = app.controller.state().track.plugins;
    REQUIRE(slots.size() == 2);
    CHECK(slots[0].missing);
    CHECK_FALSE(slots[0].hasEditor);
    CHECK_FALSE(slots[1].missing);
    waitForPlugins(app);
    CHECK(chainGain(app) == 0.5F); // only Delay is heard

    app.restart(); // saved again while missing
    app.controller.stop();
    app.pluginHost.setMissing({});
    app.runAgain();
    CHECK_FALSE(app.controller.state().track.plugins[0].missing);
    waitForPlugins(app);
    const auto& created = app.pluginHost.created();
    CHECK(created[created.size() - 2]->state() == bytes({4, 4})); // Amp, loaded before Delay
    const auto stored = storedSession(app).track.plugins;
    REQUIRE(stored.size() == 2);
    CHECK(gc::fromBase64(stored[0].state).value_or(std::vector<std::byte>{}) == bytes({4, 4}));
}

TEST_CASE(
    "The app starts before its plugins are ready, and never loses their settings", "[application][plugins][session]")
{
    App app;
    app.run();
    scanFinding(app, {"Amp"});
    app.controller.addPlugin(fakePlugin("Amp").id);
    app.pluginHost.created()[0]->restoreState(bytes({9, 8}));
    app.restart();
    const auto& created = app.pluginHost.created();
    REQUIRE(created.size() == 2);

    CHECK(app.controller.state().track.plugins[0].loading);
    CHECK(created[1]->state() != bytes({9, 8}));
    CHECK(chainGain(app) == 0.0F); // silent, not the instrument without its plugins

    SECTION("they are heard with their settings a moment later")
    {
        CHECK(created[1]->editorQuestions() == 0); // the question would wait for the plugin
        waitForPlugins(app);
        CHECK_FALSE(app.controller.state().track.plugins[0].loading);
        CHECK(created[1]->state() == bytes({9, 8}));
        CHECK(chainGain(app) == 0.5F);
        CHECK(app.controller.state().track.plugins[0].hasEditor);
        app.timer.fire(10);
        CHECK(created[1]->editorQuestions() == 1); // not on every refresh
    }
    SECTION("quitting before that keeps the saved settings")
    {
        app.controller.stop();
        CHECK(gc::fromBase64(storedSession(app).track.plugins[0].state).value_or(std::vector<std::byte>{}) ==
            bytes({9, 8}));
    }
    SECTION("a muted instrument stays muted")
    {
        app.controller.setTrackMuted(true);
        waitForPlugins(app);
        CHECK(chainGain(app) == 0.0F);
    }
    SECTION("unmuting does not let the bare instrument through")
    {
        app.controller.setTrackMuted(true);
        app.controller.setTrackMuted(false);
        CHECK(chainGain(app) == 0.0F);
    }
    SECTION("opening its window, changing the chain or recording gets it ready first")
    {
        SECTION("window")
        {
            app.controller.openPluginEditor(0);
        }
        SECTION("order")
        {
            app.controller.movePlugin(0, 0);
        }
        SECTION("chain")
        {
            app.controller.addPlugin(fakePlugin("Amp").id);
        }
        SECTION("take")
        {
            app.controller.toggleRecording();
        }
        CHECK_FALSE(app.controller.state().track.plugins[0].loading);
        CHECK(created[1]->state() == bytes({9, 8}));
        CHECK(chainGain(app) > 0.0F); // and heard at once
    }
}

TEST_CASE("After a crash the chain comes back bypassed (safe mode)", "[application][plugins][safe-mode]")
{
    App app;
    app.run();
    scanFinding(app, {"Amp"});
    app.controller.addPlugin(fakePlugin("Amp").id);
    app.timer.fire(gc::application::AppController::sessionSaveDelayTicks + 1);
    app.crash(); // no clean stop: the running marker stays
    app.runAgain();

    const auto state = app.controller.state();
    CHECK(state.safeMode);
    REQUIRE(state.track.plugins.size() == 1);
    CHECK(state.track.plugins[0].bypassed);
    CHECK(app.logLinesContaining("safe mode") == 1);

    app.controller.dismissSafeMode();
    CHECK_FALSE(app.controller.state().safeMode);

    SECTION("a clean quit ends safe mode for the next start")
    {
        app.restart();
        CHECK_FALSE(app.controller.state().safeMode);
        CHECK(app.controller.state().track.plugins[0].bypassed); // the player un-bypasses plugins one by one
    }
}

TEST_CASE("Plugin editors open and close, and closing one saves the plugin's settings", "[application][plugins]")
{
    App app;
    app.run();
    scanFinding(app, {"Amp"});
    app.controller.addPlugin(fakePlugin("Amp").id);
    CHECK(app.controller.state().track.plugins[0].hasEditor);

    app.controller.openPluginEditor(0);
    CHECK(app.controller.state().track.plugins[0].editorOpen);
    app.pluginHost.created()[0]->restoreState(bytes({5}));
    app.pluginHost.closeEditorByUser(*app.pluginHost.created()[0]);
    CHECK_FALSE(app.controller.state().track.plugins[0].editorOpen);
    app.timer.fire(gc::application::AppController::sessionSaveDelayTicks + 1);
    CHECK(gc::fromBase64(storedSession(app).track.plugins[0].state).value_or(std::vector<std::byte>{}) == bytes({5}));

    SECTION("removing a plugin closes its editor first")
    {
        app.controller.openPluginEditor(0);
        app.controller.removePlugin(0);
        CHECK(app.pluginHost.openEditors() == 0);
    }
    SECTION("the app closes every editor when it stops")
    {
        app.controller.openPluginEditor(0);
        app.controller.stop();
        CHECK(app.pluginHost.openEditors() == 0);
    }
}

TEST_CASE("Plugin settings are captured every minute", "[application][plugins]")
{
    App app;
    app.run();
    scanFinding(app, {"Amp"});
    app.controller.addPlugin(fakePlugin("Amp").id);
    app.timer.fire(gc::application::AppController::sessionSaveDelayTicks + 1);
    app.pluginHost.created()[0]->restoreState(bytes({6, 6}));

    app.timer.fire(
        gc::application::AppController::stateCaptureTicks + gc::application::AppController::sessionSaveDelayTicks);
    CHECK(
        gc::fromBase64(storedSession(app).track.plugins[0].state).value_or(std::vector<std::byte>{}) == bytes({6, 6}));
}

TEST_CASE("Session plugins convert to the stored chain and back", "[application][plugins][session]")
{
    gc::application::StoredPlugin plugin{.description = fakePlugin("Amp"), .bypassed = true, .state = bytes({0, 255})};
    const auto session = gc::application::toSessionPlugins({plugin});
    REQUIRE(session.size() == 1);
    CHECK(session[0].state == "AP8=");
    auto back = gc::application::pluginsFromSession(session);
    REQUIRE(back.size() == 1);
    back[0].description.instrument = plugin.description.instrument;
    CHECK(back[0] == plugin);

    auto broken = session;
    broken[0].state = "not base64!";
    CHECK(gc::application::pluginsFromSession(broken)[0].state.empty());
}
