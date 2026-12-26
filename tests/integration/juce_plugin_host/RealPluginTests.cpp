// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Learning test with real VST3 plugins (hidden: needs VST3_PATH, set by the Nix dev shell to Surge XT and Dragonfly
// Reverb; not in CI). Run: build/<preset>/tests/integration/gc_juce_plugin_host_tests "[plugins-real]"
// Proves on this platform that JUCE 9.0.7 loads them on the message thread, the adapter finds a track layout, and a
// prepared plugin processes without allocating and returns a state that restores.

#include "adapters/juce/plugin_host/JucePluginHost.h"
#include "adapters/juce/plugin_host/JucePluginInstance.h"
#include "support/AllocationGuard.h"
#include "support/MessageLoop.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>

TEST_CASE(
    "Every VST3 effect in VST3_PATH loads, gets a track layout and processes without allocating", "[.plugins-real]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const auto path = juce::SystemStats::getEnvironmentVariable("VST3_PATH", {});
    REQUIRE(path.isNotEmpty());
    juce::VST3PluginFormat vst3;
    juce::AudioPluginFormat& format = vst3; // the derived class hides the base's search overloads
    // FileSearchPath separates folders with ';', as Windows does; Unix lists them with ':'.
    const auto folders = juce::File::getSeparatorChar() == '/' ? path.replace(":", ";") : path;
    const auto files = format.searchPathsForPlugins(juce::FileSearchPath{folders}, true);
    REQUIRE_FALSE(files.isEmpty());

    int loaded = 0;
    for (const auto& file : files) {
        juce::OwnedArray<juce::PluginDescription> types;
        format.findAllTypesForFile(types, file);
        for (const auto* type : types) {
            if (type->isInstrument) {
                continue;
            }
            INFO(type->name.toStdString());
            juce::String error;
            auto plugin = format.createInstanceFromDescription(*type, 48'000.0, 256, error);
            REQUIRE(plugin != nullptr);
            gc::plugins::PluginDescription description;
            description.name = type->name.toStdString();
            auto instance = gc::adapters::JucePluginInstance::create(std::move(plugin), description);
            REQUIRE(instance.has_value());
            auto& effect = **instance;
            effect.prepare(48'000.0, 256);

            std::array<float, 256> left{};
            std::array<float, 256> right{};
            left[0] = 1.0F;
            const std::array<float*, 2> channels{left.data(), right.data()};
            for (int warmUp = 0; warmUp < 8; ++warmUp) {
                effect.process(std::span{channels}.first(effect.channels()), 256);
            }
            std::size_t allocations = 0;
            {
                const gc::test::AllocationGuard guard;
                effect.process(std::span{channels}.first(effect.channels()), 256);
                effect.process(std::span{channels}.first(effect.channels()), 256);
                allocations = guard.allocations();
            }
            CHECK(allocations == 0); // plugins may allocate in their first blocks: warmed up above
            const auto state = effect.state();
            CHECK_FALSE(state.empty());
            effect.restoreState(state);
            effect.release();
            ++loaded;
        }
    }
    CHECK(loaded >= 1);
}

TEST_CASE("The GuitarCam executable scans the VST3 plugins in VST3_PATH as its own worker", "[.plugins-real]")
{
    using namespace std::chrono_literals;
    const juce::ScopedJuceInitialiser_GUI gui;
    gc::adapters::JucePluginHost host{{.workerExecutable = juce::File{GC_APP_EXECUTABLE},
        .formats = gc::adapters::standardPluginFormats,
        .perPluginTimeout = 60s}};
    std::optional<gc::plugins::ScanResult> result;

    host.scan(
        {}, [](const gc::plugins::ScanProgress&) {}, [&](gc::plugins::ScanResult done) { result = std::move(done); });
    REQUIRE(gc::test::runMessageLoopUntil([&] { return result.has_value(); }, 300s));

    CHECK_FALSE(result.value().error.has_value());
    CHECK(result.value().failedFiles.empty());
    const auto has = [&](const char* name) {
        return std::ranges::any_of(result.value().found, [name](const auto& plugin) { return plugin.name == name; });
    };
    CHECK(has("Surge XT Effects"));
    CHECK(has("Dragonfly Hall Reverb"));
    const auto* hall = &*std::ranges::find_if(
        result.value().found, [](const auto& plugin) { return plugin.name == "Dragonfly Hall Reverb"; });
    const auto instance = host.load(*hall, 48'000.0, 256);
    CHECK(instance.has_value());
}

// Only Surge XT's editor: the Dragonfly editors (DPF/Pugl) need OpenGL, which the Nix shell on a non-NixOS host does
// not provide; their X error ends the process. Windows checks them by hand.
TEST_CASE("The editor of a real VST3 plugin opens and closes repeatedly", "[.plugins-real]")
{
    using namespace std::chrono_literals;
    const juce::ScopedJuceInitialiser_GUI gui;
    gc::adapters::JucePluginHost host{{.workerExecutable = juce::File{GC_APP_EXECUTABLE},
        .formats = gc::adapters::standardPluginFormats,
        .perPluginTimeout = 60s}};
    std::optional<gc::plugins::ScanResult> result;
    host.scan(
        {}, [](const gc::plugins::ScanProgress&) {}, [&](gc::plugins::ScanResult done) { result = std::move(done); });
    REQUIRE(gc::test::runMessageLoopUntil([&] { return result.has_value(); }, 300s));

    int opened = 0;
    for (const auto& description : result.value().found) {
        if (description.instrument || description.name != "Surge XT Effects") {
            continue;
        }
        INFO(description.name);
        auto instance = host.load(description, 48'000.0, 256);
        REQUIRE(instance.has_value());
        auto& plugin = *instance.value();
        if (!plugin.hasEditor()) {
            continue;
        }
        plugin.prepare(48'000.0, 256);
        for (int round = 0; round < 20; ++round) {
            host.openEditor(plugin, [] {});
            REQUIRE(host.editorOpen(plugin));
            host.closeEditor(plugin);
            REQUIRE_FALSE(host.editorOpen(plugin));
        }
        plugin.release();
        ++opened;
    }
    CHECK(opened >= 1);
}
