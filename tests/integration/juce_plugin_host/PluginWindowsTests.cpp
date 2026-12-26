// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Plugin editor windows through JucePluginHost. Hidden: needs a display, which CI does not have.
// Run: build/<preset>/tests/integration/gc_juce_plugin_host_tests "[gui]"

#include "adapters/juce/plugin_host/JucePluginHost.h"
#include "adapters/juce/plugin_host/JucePluginInstance.h"
#include "support/MessageLoop.h"
#include "support/TestJucePlugin.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <memory>
#include <vector>

namespace {

gc::adapters::JucePluginHost::Options noScanning()
{
    return {.workerExecutable = {},
        .formats = [] { return std::vector<std::unique_ptr<juce::AudioPluginFormat>>{}; },
        .perPluginTimeout = std::chrono::seconds{1}};
}

std::unique_ptr<gc::adapters::JucePluginInstance> pluginWithEditor()
{
    auto plugin =
        std::make_unique<gc::test::TestJucePlugin>(std::vector{gc::plugins::Layout{.inputs = 2, .outputs = 2}});
    plugin->setEditor([](juce::AudioProcessor& processor) {
        // NOLINTNEXTLINE(cppcoreguidelines-owning-memory) -- JUCE's createEditor contract: the caller takes it
        return new juce::GenericAudioProcessorEditor(processor);
    });
    gc::plugins::PluginDescription description;
    description.id = "test-editor";
    description.name = "Editor Test";
    auto instance = gc::adapters::JucePluginInstance::create(std::move(plugin), description);
    REQUIRE(instance.has_value());
    return std::move(instance).value();
}

juce::DocumentWindow* windowTitled(const juce::String& title)
{
    auto& desktop = juce::Desktop::getInstance();
    for (int i = 0; i < desktop.getNumComponents(); ++i) {
        if (auto* window = dynamic_cast<juce::DocumentWindow*>(desktop.getComponent(i));
            window != nullptr && window->getName() == title) {
            return window;
        }
    }
    return nullptr;
}

} // namespace

TEST_CASE("Plugin editors open, close and reopen where they were", "[.gui]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    auto instance = pluginWithEditor();
    {
        gc::adapters::JucePluginHost host{noScanning()};
        for (int round = 0; round < 20; ++round) {
            host.openEditor(*instance, [] {});
            REQUIRE(host.editorOpen(*instance));
            host.openEditor(*instance, [] {}); // a second open only brings it to the front
            host.closeEditor(*instance);
            REQUIRE_FALSE(host.editorOpen(*instance));
        }
        CHECK(instance->plugin().getActiveEditor() == nullptr);

        int closedByUser = 0;
        host.openEditor(*instance, [&closedByUser] { ++closedByUser; });
        auto* window = windowTitled("Editor Test");
        REQUIRE(window != nullptr);
        window->setTopLeftPosition(140, 90);
        window->closeButtonPressed();
        CHECK(gc::test::runMessageLoopUntil([&] { return closedByUser == 1; }, std::chrono::seconds{2}));
        CHECK_FALSE(host.editorOpen(*instance));
        CHECK(windowTitled("Editor Test") == nullptr);

        host.openEditor(*instance, [] {});
        window = windowTitled("Editor Test");
        REQUIRE(window != nullptr);
        CHECK(window->getPosition() == juce::Point<int>{140, 90});
        // The host goes first, with the editor still open: it closes the window before the plugin can go.
    }
    CHECK(instance->plugin().getActiveEditor() == nullptr);
}
