// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The plugin chain view and the plugin browser: every control reaches the right intent, and the views
// survive a chain that changes while one of their buttons is being clicked.

#include "adapters/juce/ui/PluginBrowser.h"
#include "adapters/juce/ui/PluginChainView.h"
#include "adapters/juce/ui/PluginText.h"
#include "integration/juce_ui/RecordingActions.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using gc::application::AppState;
using gc::application::PluginSlotView;
using gc::test::RecordingActions;

namespace {

/// What a click does, without the message loop JUCE posts clicks through.
void click(juce::Component* component)
{
    auto* button = dynamic_cast<juce::Button*>(component);
    REQUIRE(button != nullptr);
    REQUIRE(button->isEnabled());
    if (button->getClickingTogglesState()) {
        button->setToggleState(!button->getToggleState(), juce::sendNotificationSync);
    } else {
        button->onClick();
    }
}

juce::Component* control(juce::Component& view, int slot, const juce::String& id)
{
    auto* row = view.findChildWithID("slot-" + juce::String{slot});
    REQUIRE(row != nullptr);
    return row->findChildWithID(id);
}

/// The entry `text` of a row's menu.
juce::PopupMenu::Item menuItem(const gc::adapters::PluginChainView& view, std::size_t row, const juce::String& text)
{
    juce::PopupMenu::MenuItemIterator items{view.rowMenu(row)};
    bool found = false;
    while (!found && items.next()) {
        found = items.getItem().text == text;
    }
    INFO("Menu entry " << text);
    REQUIRE(found);
    return items.getItem();
}

AppState chainOf(std::vector<PluginSlotView> slots)
{
    AppState state;
    state.track.plugins = std::move(slots);
    return state;
}

PluginSlotView slot(const std::string& name)
{
    return {
        .name = name, .vendor = "Vendor", .bypassed = false, .missing = false, .hasEditor = true, .editorOpen = false};
}

} // namespace

TEST_CASE("Each plugin row sends its own intents", "[juce_ui][plugins]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::PluginChainView view{actions};
    view.setSize(800, 300);
    auto open = slot("Delay");
    open.editorOpen = true;
    auto missing = slot("Gone");
    missing.missing = true;
    missing.hasEditor = false;
    view.show(chainOf({slot("Amp"), open, missing}));

    click(control(view, 0, "bypass"));
    click(control(view, 0, "edit"));
    click(control(view, 1, "edit"));
    menuItem(view, 1, "Move up").action();
    menuItem(view, 1, "Move down").action();
    menuItem(view, 2, "Remove").action();
    CHECK(actions.intents ==
        std::vector<std::string>{"setPluginBypassed 0 1", "openPluginEditor 0", "closePluginEditor 1", "movePlugin 1 0",
            "movePlugin 1 2", "removePlugin 2"});

    CHECK_FALSE(menuItem(view, 0, "Move up").isEnabled);   // already first
    CHECK_FALSE(menuItem(view, 2, "Move down").isEnabled); // already last
    CHECK_FALSE(control(view, 2, "edit")->isEnabled());    // missing: nothing to open
    CHECK_FALSE(control(view, 2, "bypass")->isEnabled());
    CHECK(control(view, 1, "more")->getTitle() == "Move or remove Delay"); // screen readers say which plugin
    CHECK(view.findChildWithID("slot-3") == nullptr);
}

TEST_CASE("A row survives the chain changing during its own click", "[juce_ui][plugins]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::PluginChainView view{actions};
    view.setSize(800, 300);
    view.show(chainOf({slot("Amp"), slot("Delay")}));
    actions.onIntent = [&view](const std::string& intent) {
        if (intent == "removePlugin 0") {
            view.show(chainOf({slot("Delay")})); // the controller publishes while the click runs
        }
    };

    menuItem(view, 0, "Remove").action();

    CHECK(control(view, 0, "more")->getTitle() == "Move or remove Delay");
    CHECK(view.findChildWithID("slot-1") == nullptr);
}

TEST_CASE("The browser lists, searches and adds plugins", "[juce_ui][plugins]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    RecordingActions actions;
    gc::adapters::PluginBrowser browser{actions};
    int added = 0;
    browser.setOnAdded([&added] { ++added; });
    AppState state;
    state.pluginBrowser.knownCount = 2;
    state.pluginBrowser.results = {
        {.id = "amp-id", .name = "Amp", .vendor = "Vendor"}, {.id = "delay-id", .name = "Delay", .vendor = "Other"}};
    browser.show(state);

    auto* list = dynamic_cast<juce::ListBox*>(browser.findChildWithID("list"));
    REQUIRE(list != nullptr);
    CHECK(list->getListBoxModel()->getNumRows() == 2);
    CHECK(list->getSelectedRow() == 0); // the first result is ready for Enter

    auto* search = dynamic_cast<juce::TextEditor*>(browser.findChildWithID("search"));
    REQUIRE(search != nullptr);
    search->setText("del");
    search->onTextChange();
    list->selectRow(1);
    click(browser.findChildWithID("add"));
    click(browser.findChildWithID("rescan"));

    CHECK(actions.intents == std::vector<std::string>{"setPluginSearch del", "addPlugin delay-id", "scanPlugins"});
    CHECK(added == 1);

    SECTION("while scanning, the rescan button stops the scan")
    {
        state.pluginBrowser.scanning = true;
        browser.show(state);
        click(browser.findChildWithID("rescan"));
        CHECK(actions.intents.back() == "cancelPluginScan");
        CHECK_FALSE(browser.findChildWithID("fromFile")->isEnabled());
    }
}

TEST_CASE("The browser status line explains scans and failures", "[juce_ui][plugins]")
{
    gc::application::PluginBrowserState browser;
    CHECK(gc::adapters::describeBrowserStatus(browser).startsWith("No plugins found yet"));

    browser.scanning = true;
    CHECK(gc::adapters::describeBrowserStatus(browser) == "Looking for plugins...");
    browser.scanDone = 2;
    browser.scanTotal = 10;
    // An absolute path on every OS, as the scanner reports them.
    browser.scanCurrent =
        juce::File::getCurrentWorkingDirectory().getChildFile("Amp.vst3").getFullPathName().toStdString();
    CHECK(gc::adapters::describeBrowserStatus(browser) == "Scanning plugin 3 of 10: Amp.vst3");

    browser.scanning = false;
    browser.knownCount = 12;
    browser.failedCount = 1;
    CHECK(gc::adapters::describeBrowserStatus(browser) ==
        "12 plugins installed. 1 could not be scanned and are skipped; use \"Add from file\" to try one again.");
}

TEST_CASE("Every plugin problem has a heading and an explanation", "[juce_ui][plugins]")
{
    for (const auto code : {gc::ErrorCode::NotFound, gc::ErrorCode::Unimplemented, gc::ErrorCode::Unavailable,
             gc::ErrorCode::InvalidArgument, gc::ErrorCode::Internal}) {
        const auto text = gc::adapters::describePluginProblem({.code = code, .message = "x", .context = {}});
        CHECK(text.heading.isNotEmpty());
        CHECK(text.message.isNotEmpty());
    }
}
