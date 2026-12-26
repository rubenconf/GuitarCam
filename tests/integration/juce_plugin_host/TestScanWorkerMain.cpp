// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The scanner worker for the plugin host tests: the production worker class with the fake plugin format.
// Started by PluginScanClient with JUCE's worker command line; it has no other use.

#include "adapters/juce/plugin_host/PluginScanWorker.h"
#include "support/FakePluginFormat.h"

#include <juce_events/juce_events.h>

#include <memory>
#include <vector>

namespace {

class TestScanWorker final : public juce::JUCEApplicationBase {
public:
    const juce::String getApplicationName() override { return "GuitarCam test scan worker"; }
    const juce::String getApplicationVersion() override { return "1"; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void initialise(const juce::String& commandLine) override
    {
        std::vector<std::unique_ptr<juce::AudioPluginFormat>> formats;
        formats.push_back(std::make_unique<gc::test::FakePluginFormat>());
        worker_ = gc::adapters::PluginScanWorker::startIfRequested(commandLine, std::move(formats));
        if (worker_ == nullptr) {
            quit();
        }
    }
    void shutdown() override { worker_.reset(); }
    void anotherInstanceStarted(const juce::String& /*commandLine*/) override {}
    void systemRequestedQuit() override { quit(); }
    void suspended() override {}
    void resumed() override {}
    void unhandledException(const std::exception* /*exception*/, const juce::String& /*file*/, int /*line*/) override {}

private:
    std::unique_ptr<gc::adapters::PluginScanWorker> worker_;
};

} // namespace

START_JUCE_APPLICATION(TestScanWorker)
