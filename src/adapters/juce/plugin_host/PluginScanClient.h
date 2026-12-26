// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "adapters/juce/plugin_host/PluginScanProtocol.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <vector>

namespace gc::adapters {

/// The app side of plugin scanning: starts the scanner worker process and asks it to scan one file at a time,
/// waiting at most a timeout. Used from the scan thread only. A crash or a hang ends the worker; the next request
/// starts a new one.
class PluginScanClient {
public:
    enum class Outcome : std::uint8_t { Scanned, Crashed, TimedOut, Cancelled, NotStarted };

    struct Answer {
        Outcome outcome{Outcome::NotStarted};
        std::vector<::juce::PluginDescription> found;
    };

    PluginScanClient(::juce::File workerExecutable, std::chrono::milliseconds timeout);
    PluginScanClient(const PluginScanClient&) = delete;
    PluginScanClient& operator=(const PluginScanClient&) = delete;
    PluginScanClient(PluginScanClient&&) = delete;
    PluginScanClient& operator=(PluginScanClient&&) = delete;
    ~PluginScanClient();

    /// Blocks until the worker answers, crashes, the timeout passes or `cancelled()` returns true (polled).
    [[nodiscard]] Answer scan(const scanprotocol::Request& request, const std::function<bool()>& cancelled);

private:
    class Connection;

    ::juce::File workerExecutable_;
    std::chrono::milliseconds timeout_;
    std::unique_ptr<Connection> connection_;
};

} // namespace gc::adapters
