// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <mutex>
#include <vector>

namespace gc::adapters {

/// Process-separation identifier shared by the app and its scanner worker.
inline constexpr const char* pluginScanWorkerId = "gc-plugin-scan-worker";

/// The scanner side of plugin scanning: the same executable, started by `PluginScanClient` with a worker argument,
/// scans one plugin file per request on its message thread and answers with the plugin descriptions found (XML). When
/// the app goes away the worker quits. Pattern from JUCE 9.0.7 `extras/AudioPluginHost` (`PluginScannerSubprocess`,
/// ISC).
class PluginScanWorker final : private ::juce::ChildProcessWorker, private ::juce::AsyncUpdater {
public:
    /// Returns a running worker when `commandLine` is a worker command line (the caller keeps it alive and starts no
    /// user interface), or null for a normal start.
    [[nodiscard]] static std::unique_ptr<PluginScanWorker> startIfRequested(
        const ::juce::String& commandLine, std::vector<std::unique_ptr<::juce::AudioPluginFormat>> formats);

    PluginScanWorker(const PluginScanWorker&) = delete;
    PluginScanWorker& operator=(const PluginScanWorker&) = delete;
    PluginScanWorker(PluginScanWorker&&) = delete;
    PluginScanWorker& operator=(PluginScanWorker&&) = delete;
    ~PluginScanWorker() override;

private:
    explicit PluginScanWorker(std::vector<std::unique_ptr<::juce::AudioPluginFormat>> formats);

    void handleMessageFromCoordinator(const ::juce::MemoryBlock& message) override;
    void handleConnectionLost() override;
    void handleAsyncUpdate() override;

    std::vector<std::unique_ptr<::juce::AudioPluginFormat>> formats_;
    std::mutex mutex_;
    std::vector<::juce::MemoryBlock> pending_; // requests received on the connection thread, guarded by mutex_
};

} // namespace gc::adapters
