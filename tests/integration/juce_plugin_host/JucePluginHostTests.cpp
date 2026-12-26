// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// JucePluginHost with the scanner worker process: a test worker executable (TestScanWorkerMain.cpp) scans
// `.fake` files with FakePluginFormat, whose scans can crash or hang.

#include "adapters/juce/plugin_host/JucePluginHost.h"

#include "support/FakePluginFormat.h"
#include "support/MessageLoop.h"
#include "support/TemporaryDirectory.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace std::chrono_literals;

namespace {

/// A folder of fake plugin files and a host that scans it through the test worker.
struct Rig {
    const juce::ScopedJuceInitialiser_GUI gui;
    gc::test::TemporaryDirectory temporary;
    juce::File folder{juce::String{temporary.path().string()}};
    std::unique_ptr<gc::adapters::JucePluginHost> host;
    std::optional<gc::plugins::ScanResult> result;
    std::vector<gc::plugins::ScanProgress> progress;

    explicit Rig(const std::vector<std::string>& files, juce::File worker = juce::File{GC_TEST_SCAN_WORKER},
        std::chrono::milliseconds timeout = 1'500ms)
    {
        for (const auto& name : files) {
            REQUIRE(folder.getChildFile(name).replaceWithText("fake"));
        }
        host = std::make_unique<gc::adapters::JucePluginHost>(
            gc::adapters::JucePluginHost::Options{.workerExecutable = std::move(worker),
                .formats =
                    [path = juce::FileSearchPath{folder.getFullPathName()}] {
                        std::vector<std::unique_ptr<juce::AudioPluginFormat>> formats;
                        formats.push_back(std::make_unique<gc::test::FakePluginFormat>(path));
                        return formats;
                    },
                .perPluginTimeout = timeout});
    }

    [[nodiscard]] std::string path(const std::string& name) const
    {
        return folder.getChildFile(name).getFullPathName().toStdString();
    }

    void scan(std::vector<std::string> skip = {})
    {
        host->scan(
            std::move(skip), [this](const gc::plugins::ScanProgress& step) { progress.push_back(step); },
            [this](gc::plugins::ScanResult done) { result = std::move(done); });
        REQUIRE(gc::test::runMessageLoopUntil([this] { return result.has_value(); }, 30s));
    }
};

std::vector<std::string> names(const std::vector<gc::plugins::PluginDescription>& found)
{
    std::vector<std::string> list;
    list.reserve(found.size());
    for (const auto& description : found) {
        list.push_back(description.name);
    }
    std::ranges::sort(list);
    return list;
}

} // namespace

TEST_CASE("A scan lists the plugins and marks the ones that crash, hang or hold none as failed", "[plugins][scan]")
{
    Rig rig{{"amp.fake", "crash.fake", "delay.fake", "empty.fake", "hang.fake", "notes.txt"}};

    rig.scan();

    REQUIRE(rig.result.has_value());
    CHECK(names(rig.result.value().found) == std::vector<std::string>{"amp", "delay"});
    auto failed = rig.result.value().failedFiles;
    std::ranges::sort(failed);
    CHECK(failed == std::vector{rig.path("crash.fake"), rig.path("empty.fake"), rig.path("hang.fake")});
    CHECK_FALSE(rig.result.value().error.has_value());
    CHECK_FALSE(rig.host->scanning());
    REQUIRE(rig.progress.size() == 5);
    CHECK(rig.progress.back().total == 5);
}

TEST_CASE("A scan describes each plugin and skips the files it is told to", "[plugins][scan]")
{
    Rig rig{{"amp.fake", "crash.fake"}};

    rig.scan({rig.path("crash.fake")});

    REQUIRE(rig.result.has_value());
    REQUIRE(rig.result.value().found.size() == 1);
    const auto& amp = rig.result.value().found.front();
    CHECK(amp.name == "amp");
    CHECK(amp.vendor == "Fake Vendor");
    CHECK(amp.format == "Fake");
    CHECK(amp.file == rig.path("amp.fake"));
    CHECK_FALSE(amp.id.empty());
    CHECK_FALSE(amp.instrument);
    CHECK(rig.result.value().failedFiles.empty());
}

TEST_CASE("A scanned plugin loads as a track effect", "[plugins][scan]")
{
    Rig rig{{"amp.fake"}};
    rig.scan();
    REQUIRE(rig.result.has_value());
    REQUIRE(rig.result.value().found.size() == 1);

    const auto instance = rig.host->load(rig.result.value().found.front(), 48'000.0, 256);

    REQUIRE(instance.has_value());
    CHECK(instance.value()->channels() == 2);
    CHECK(instance.value()->description().name == "amp");
}

TEST_CASE("Loading a plugin that is gone or unreadable explains why", "[plugins][scan]")
{
    Rig rig{{"amp.fake"}};
    rig.scan();
    REQUIRE(rig.result.has_value());
    REQUIRE(rig.result.value().found.size() == 1);
    auto unreadable = rig.result.value().found.front();
    unreadable.hostData = "not xml";
    REQUIRE(rig.folder.getChildFile("amp.fake").deleteFile());

    const auto gone = rig.host->load(rig.result.value().found.front(), 48'000.0, 256);
    const auto broken = rig.host->load(unreadable, 48'000.0, 256);

    REQUIRE_FALSE(gone.has_value());
    CHECK(gone.error().code == gc::ErrorCode::NotFound);
    REQUIRE_FALSE(broken.has_value());
    CHECK(broken.error().code == gc::ErrorCode::InvalidArgument);
}

TEST_CASE("Adding a plugin from a file scans just that file", "[plugins][scan]")
{
    Rig rig{{"amp.fake", "delay.fake", "readme.txt"}};
    std::optional<gc::plugins::ScanResult> plugin;
    std::optional<gc::plugins::ScanResult> other;

    rig.host->scanFile(rig.path("delay.fake"), [&](gc::plugins::ScanResult done) {
        plugin = std::move(done);
        rig.host->scanFile(rig.path("readme.txt"), [&](gc::plugins::ScanResult second) { other = std::move(second); });
    });
    REQUIRE(gc::test::runMessageLoopUntil([&] { return other.has_value(); }, 30s));

    CHECK(names(plugin.value().found) == std::vector<std::string>{"delay"});
    REQUIRE(other.value().error.has_value());
    CHECK(other.value().error.value().code == gc::ErrorCode::InvalidArgument);
}

TEST_CASE("A cancelled scan stops at once and reports nothing", "[plugins][scan]")
{
    Rig rig{{"hang.fake", "amp.fake"}, juce::File{GC_TEST_SCAN_WORKER}, 60s};
    bool called = false;
    rig.host->scan({}, [](const gc::plugins::ScanProgress&) {}, [&](const gc::plugins::ScanResult&) { called = true; });

    const auto started = std::chrono::steady_clock::now();
    rig.host->cancelScan();
    const auto took = std::chrono::steady_clock::now() - started;
    gc::test::runMessageLoopUntil([] { return false; }, 300ms);

    CHECK_FALSE(called);
    CHECK_FALSE(rig.host->scanning());
    CHECK(took < 5s);
}

TEST_CASE("A scanner that cannot start is reported as an error", "[plugins][scan]")
{
    Rig rig{{"amp.fake"}, juce::File{GC_TEST_SCAN_WORKER}.getSiblingFile("no-such-worker")};

    rig.scan();

    REQUIRE(rig.result.has_value());
    REQUIRE(rig.result.value().error.has_value());
    CHECK(rig.result.value().error.value().code == gc::ErrorCode::FailedPrecondition);
}
