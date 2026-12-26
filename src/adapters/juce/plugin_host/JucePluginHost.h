// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "adapters/juce/plugin_host/PluginWindows.h"
#include "core/plugins/ports/PluginHost.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace gc::adapters {

/// `PluginHost` over JUCE's plugin formats (VST3 in the app). Scans on its own thread through the scanner worker
/// process; loads plugins on the main thread.
class JucePluginHost final : public plugins::PluginHost {
public:
    using FormatFactory = std::function<std::vector<std::unique_ptr<::juce::AudioPluginFormat>>()>;

    struct Options {
        ::juce::File workerExecutable; ///< this executable in the app
        FormatFactory formats;         ///< the same list the worker uses
        std::chrono::milliseconds perPluginTimeout{std::chrono::seconds{30}};
    };

    explicit JucePluginHost(Options options);
    JucePluginHost(const JucePluginHost&) = delete;
    JucePluginHost& operator=(const JucePluginHost&) = delete;
    JucePluginHost(JucePluginHost&&) = delete;
    JucePluginHost& operator=(JucePluginHost&&) = delete;
    ~JucePluginHost() override;

    void scan(std::vector<std::string> skipFiles, ProgressCallback onProgress, DoneCallback onDone) override;
    void scanFile(std::string file, DoneCallback onDone) override;
    void cancelScan() override;
    [[nodiscard]] bool scanning() const override;

    [[nodiscard]] Expected<std::unique_ptr<plugins::PluginInstance>> load(
        const plugins::PluginDescription& description, double sampleRate, std::size_t maxFrames) override;

    void openEditor(plugins::PluginInstance& instance, std::function<void()> onClosedByUser) override;
    void closeEditor(const plugins::PluginInstance& instance) override;
    [[nodiscard]] bool editorOpen(const plugins::PluginInstance& instance) const override;

private:
    using FileList = std::vector<std::pair<::juce::String, ::juce::String>>; // format name, file

    void start(std::function<FileList()> listFiles, ProgressCallback onProgress, DoneCallback onDone);
    void finish();

    Options options_;
    std::vector<std::unique_ptr<::juce::AudioPluginFormat>> formats_; // main thread: listing files and loading
    std::jthread thread_;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true); // callbacks posted to the main thread check it
    bool scanning_{false};
    PluginWindows windows_;
};

/// The plugin formats GuitarCam hosts (VST3), for the host and its scanner worker.
[[nodiscard]] std::vector<std::unique_ptr<::juce::AudioPluginFormat>> standardPluginFormats();

/// The core's view of a JUCE description; `hostData` keeps the JUCE XML needed to load it again.
[[nodiscard]] plugins::PluginDescription toPluginDescription(const ::juce::PluginDescription& description);

} // namespace gc::adapters
