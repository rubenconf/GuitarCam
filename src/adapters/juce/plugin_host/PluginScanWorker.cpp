// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/plugin_host/PluginScanWorker.h"

#include "adapters/juce/plugin_host/PluginScanProtocol.h"

#include <cstdlib>
#include <utility>

namespace gc::adapters {

std::unique_ptr<PluginScanWorker> PluginScanWorker::startIfRequested(
    const ::juce::String& commandLine, std::vector<std::unique_ptr<::juce::AudioPluginFormat>> formats)
{
    std::unique_ptr<PluginScanWorker> worker{new PluginScanWorker{std::move(formats)}};
    if (!worker->initialiseFromCommandLine(commandLine, pluginScanWorkerId)) {
        return nullptr;
    }
    return worker;
}

PluginScanWorker::PluginScanWorker(std::vector<std::unique_ptr<::juce::AudioPluginFormat>> formats)
    : formats_{std::move(formats)}
{}

PluginScanWorker::~PluginScanWorker()
{
    cancelPendingUpdate();
}

void PluginScanWorker::handleMessageFromCoordinator(const ::juce::MemoryBlock& message)
{
    // Connection thread: plugins are scanned on the message thread (VST3 expects it).
    {
        const std::scoped_lock lock{mutex_};
        pending_.push_back(message);
    }
    triggerAsyncUpdate();
}

void PluginScanWorker::handleConnectionLost()
{
    // Called on the connection thread when the app goes away, asks the worker to stop, or stops pinging (it gave up
    // on a hung scan). The message thread may be stuck inside that plugin, so a normal quit could never run: end the
    // process now (a hung worker notices when pings stop, within 8 s). A worker holds nothing to save.
    std::_Exit(0);
}

void PluginScanWorker::handleAsyncUpdate()
{
    std::vector<::juce::MemoryBlock> requests;
    {
        const std::scoped_lock lock{mutex_};
        requests.swap(pending_);
    }
    for (const auto& message : requests) {
        const auto request = scanprotocol::decodeRequest(message);
        ::juce::OwnedArray<::juce::PluginDescription> found;
        for (const auto& format : formats_) {
            if (format->getName() == request.formatName) {
                format->findAllTypesForFile(found, request.file);
            }
        }
        sendMessageToCoordinator(scanprotocol::encodeResponse(found));
    }
}

} // namespace gc::adapters
