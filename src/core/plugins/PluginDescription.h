// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <string>

namespace gc::plugins {

/// What the catalogue knows about one plugin, without loading it. `id` is the host adapter's stable identifier
/// (format, file and plugin id): two plugins in one file have different ids.
struct PluginDescription {
    std::string id;
    std::string name;
    std::string vendor;
    std::string version;
    std::string format;
    std::string file;
    bool instrument{false};
    std::string hostData; ///< what the host adapter needs to load it again (opaque to the core)

    bool operator==(const PluginDescription&) const = default;
};

} // namespace gc::plugins
