// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/plugins/PluginCatalog.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using gc::plugins::PluginCatalog;
using gc::plugins::PluginDescription;
using gc::plugins::ScanResult;

namespace {

PluginDescription plugin(std::string name, std::string vendor = "Vendor", bool instrument = false)
{
    PluginDescription description;
    description.id = "id-" + name;
    description.file = "/plugins/" + name + ".vst3";
    description.name = std::move(name);
    description.vendor = std::move(vendor);
    description.instrument = instrument;
    return description;
}

ScanResult scanned(std::vector<PluginDescription> found, std::vector<std::string> failed = {})
{
    return ScanResult{.found = std::move(found), .failedFiles = std::move(failed), .cancelled = false, .error = {}};
}

std::vector<std::string> names(const std::vector<const PluginDescription*>& list)
{
    std::vector<std::string> result;
    result.reserve(list.size());
    for (const auto* entry : list) {
        result.push_back(entry->name);
    }
    return result;
}

} // namespace

TEST_CASE("A full scan replaces the plugin list and adds its failures", "[plugins][catalog]")
{
    PluginCatalog catalog{.plugins = {plugin("Old")}, .failedFiles = {"/plugins/crash.vst3"}};

    catalog.applyScan(scanned({plugin("Amp"), plugin("Delay")}, {"/plugins/hang.vst3"}));

    CHECK(catalog.plugins == std::vector{plugin("Amp"), plugin("Delay")});
    CHECK(catalog.failedFiles == std::vector<std::string>{"/plugins/crash.vst3", "/plugins/hang.vst3"});
}

TEST_CASE("A cancelled or impossible scan leaves the catalogue as it was", "[plugins][catalog]")
{
    PluginCatalog catalog{.plugins = {plugin("Amp")}, .failedFiles = {}};
    auto cancelled = scanned({});
    cancelled.cancelled = true;
    auto impossible = scanned({});
    impossible.error = gc::Error{.code = gc::ErrorCode::FailedPrecondition, .message = "no scanner", .context = {}};

    catalog.applyScan(cancelled);
    catalog.applyScan(impossible);

    CHECK(catalog.plugins == std::vector{plugin("Amp")});
}

TEST_CASE("Adding from a file retries a failed plugin and keeps the rest", "[plugins][catalog]")
{
    PluginCatalog catalog{.plugins = {plugin("Amp")}, .failedFiles = {"/plugins/Delay.vst3"}};

    catalog.applyFileScan("/plugins/Delay.vst3", scanned({plugin("Delay")}));
    catalog.applyFileScan("/plugins/Broken.vst3", scanned({}));

    CHECK(catalog.plugins == std::vector{plugin("Amp"), plugin("Delay")});
    CHECK(catalog.failedFiles == std::vector<std::string>{"/plugins/Broken.vst3"});
}

TEST_CASE("Adding a plugin again updates it instead of listing it twice", "[plugins][catalog]")
{
    PluginCatalog catalog{.plugins = {plugin("Amp")}, .failedFiles = {}};
    auto newer = plugin("Amp");
    newer.version = "2.0";

    catalog.applyFileScan(newer.file, scanned({newer}));

    REQUIRE(catalog.plugins.size() == 1);
    CHECK(catalog.plugins.front().version == "2.0");
}

TEST_CASE("Search finds effects by name or vendor, ignoring case, sorted by name", "[plugins][catalog]")
{
    const PluginCatalog catalog{.plugins = {plugin("Reverb", "Dragonfly"), plugin("Archetype", "Neural DSP"),
                                    plugin("Synth", "Surge", true), plugin("Delay", "Neural DSP")},
        .failedFiles = {}};

    CHECK(names(catalog.search("")) == std::vector<std::string>{"Archetype", "Delay", "Reverb"});
    CHECK(names(catalog.search("neural")) == std::vector<std::string>{"Archetype", "Delay"});
    CHECK(names(catalog.search("VERB")) == std::vector<std::string>{"Reverb"});
    CHECK(catalog.search("synth").empty());
    REQUIRE(catalog.find("id-Delay") != nullptr);
    CHECK(catalog.find("id-Delay")->name == "Delay");
    CHECK(catalog.find("missing") == nullptr);
}
