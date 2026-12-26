// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/plugins/PluginCatalog.h"

#include <algorithm>
#include <cctype>
#include <tuple>

namespace gc::plugins {

namespace {

char lower(char c)
{
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool containsIgnoringCase(std::string_view text, std::string_view part)
{
    return part.empty() || !std::ranges::search(text, part, {}, lower, lower).empty();
}

void addFailed(std::vector<std::string>& failed, const std::string& file)
{
    if (!std::ranges::contains(failed, file)) {
        failed.push_back(file);
    }
}

} // namespace

void PluginCatalog::applyScan(const ScanResult& result)
{
    if (result.cancelled || result.error) {
        return;
    }
    plugins = result.found;
    for (const auto& file : result.failedFiles) {
        addFailed(failedFiles, file);
    }
}

void PluginCatalog::applyFileScan(const std::string& file, const ScanResult& result)
{
    if (result.cancelled || result.error) {
        return;
    }
    for (const auto& found : result.found) {
        std::erase_if(plugins, [&found](const PluginDescription& known) { return known.id == found.id; });
        plugins.push_back(found);
    }
    if (result.found.empty()) {
        addFailed(failedFiles, file);
    } else {
        std::erase(failedFiles, file);
    }
}

std::vector<const PluginDescription*> PluginCatalog::search(std::string_view text) const
{
    std::vector<const PluginDescription*> matches;
    for (const auto& plugin : plugins) {
        if (!plugin.instrument &&
            (containsIgnoringCase(plugin.name, text) || containsIgnoringCase(plugin.vendor, text))) {
            matches.push_back(&plugin);
        }
    }
    std::ranges::sort(matches, [](const PluginDescription* a, const PluginDescription* b) {
        return std::tie(a->name, a->vendor) < std::tie(b->name, b->vendor);
    });
    return matches;
}

const PluginDescription* PluginCatalog::find(std::string_view id) const
{
    const auto found = std::ranges::find(plugins, id, &PluginDescription::id);
    return found == plugins.end() ? nullptr : &*found;
}

} // namespace gc::plugins
