// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/plugins/PluginDescription.h"
#include "core/plugins/ports/PluginHost.h"

#include <string>
#include <string_view>
#include <vector>

namespace gc::plugins {

/// The plugins GuitarCam knows: what the last scan found, plus the files that failed to scan. Failed files are
/// skipped by later scans (not retried forever); adding one from its file retries it.
struct PluginCatalog {
    std::vector<PluginDescription> plugins;
    std::vector<std::string> failedFiles;

    bool operator==(const PluginCatalog&) const = default;

    /// A finished full scan replaces the list (uninstalled plugins disappear) and adds its failures. A cancelled or
    /// impossible scan changes nothing.
    void applyScan(const ScanResult& result);
    /// A single-file scan ("add from file") adds or updates its plugins; a plugin that now loads leaves the failed
    /// list.
    void applyFileScan(const std::string& file, const ScanResult& result);

    /// Effects (not instruments) whose name or vendor contains `text`, ignoring case; all effects for an empty text.
    /// Sorted by name, then vendor.
    [[nodiscard]] std::vector<const PluginDescription*> search(std::string_view text) const;
    [[nodiscard]] const PluginDescription* find(std::string_view id) const;
};

} // namespace gc::plugins
