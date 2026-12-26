// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/plugins/PluginDescription.h"
#include "core/plugins/ports/PluginInstance.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gc::plugins {

/// Progress of a scan, reported on the main thread.
struct ScanProgress {
    std::size_t done{0};
    std::size_t total{0};
    std::string current; ///< file being scanned
};

/// Outcome of a scan, reported once on the main thread.
struct ScanResult {
    std::vector<PluginDescription> found;
    std::vector<std::string> failedFiles; ///< crashed, hung or refused to load
    bool cancelled{false};
    std::optional<Error> error; ///< the scan could not run at all (e.g. the scanner process did not start)
};

/// Driven port: finds and loads plugins. Every call is made on the main thread, and callbacks
/// arrive on it. Scanning happens out of the app's process: a plugin that crashes or hangs while being
/// scanned is reported as failed and the scan goes on.
class PluginHost {
public:
    using ProgressCallback = std::function<void(const ScanProgress&)>;
    using DoneCallback = std::function<void(ScanResult)>;

    PluginHost() = default;
    PluginHost(const PluginHost&) = delete;
    PluginHost& operator=(const PluginHost&) = delete;
    PluginHost(PluginHost&&) = delete;
    PluginHost& operator=(PluginHost&&) = delete;
    virtual ~PluginHost() = default;

    /// Scans the standard plugin folders (and VST3_PATH), skipping `skipFiles` (known failures). Ignored while a scan
    /// runs. After `cancelScan` or the host's destruction no callback is made.
    virtual void scan(std::vector<std::string> skipFiles, ProgressCallback onProgress, DoneCallback onDone) = 0;
    /// Scans one plugin file chosen by the user ("add from file").
    virtual void scanFile(std::string file, DoneCallback onDone) = 0;
    virtual void cancelScan() = 0;
    [[nodiscard]] virtual bool scanning() const = 0;

    /// Loads a plugin with a mono or stereo layout. NotFound (no longer installed), Unimplemented (no layout a track
    /// can use), Internal (the plugin refused to load). The rate and block size are hints for the plugin's set-up;
    /// the instance still needs `prepare`.
    [[nodiscard]] virtual Expected<std::unique_ptr<PluginInstance>> load(
        const PluginDescription& description, double sampleRate, std::size_t maxFrames) = 0;

    /// Opens the plugin's own window, or brings it to the front; `instance` must come from this host's `load`.
    /// `onClosedByUser` runs (later, on the main thread) after the player closed the window. The caller closes the
    /// editor before it destroys the instance.
    virtual void openEditor(PluginInstance& instance, std::function<void()> onClosedByUser) = 0;
    virtual void closeEditor(const PluginInstance& instance) = 0;
    [[nodiscard]] virtual bool editorOpen(const PluginInstance& instance) const = 0;
};

} // namespace gc::plugins
