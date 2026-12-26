// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/plugin_host/JucePluginHost.h"

#include "adapters/juce/plugin_host/JucePluginInstance.h"
#include "adapters/juce/plugin_host/PluginScanClient.h"

#include <algorithm>
#include <utility>

namespace gc::adapters {

namespace {

std::string text(const ::juce::String& value)
{
    return value.toStdString();
}

/// Posts `call` to the main thread; it is dropped when the host has been destroyed or the scan cancelled.
template <typename Call>
void post(const std::weak_ptr<bool>& alive, Call call)
{
    ::juce::MessageManager::callAsync([alive, call = std::move(call)]() mutable {
        if (alive.lock() != nullptr) {
            call();
        }
    });
}

} // namespace

std::vector<std::unique_ptr<::juce::AudioPluginFormat>> standardPluginFormats()
{
    std::vector<std::unique_ptr<::juce::AudioPluginFormat>> formats;
    formats.push_back(std::make_unique<::juce::VST3PluginFormat>());
    return formats;
}

plugins::PluginDescription toPluginDescription(const ::juce::PluginDescription& description)
{
    return plugins::PluginDescription{.id = text(description.createIdentifierString()),
        .name = text(description.name),
        .vendor = text(description.manufacturerName),
        .version = text(description.version),
        .format = text(description.pluginFormatName),
        .file = text(description.fileOrIdentifier),
        .instrument = description.isInstrument,
        .hostData =
            text(description.createXml()->toString(::juce::XmlElement::TextFormat{}.singleLine().withoutHeader()))};
}

JucePluginHost::JucePluginHost(Options options)
    : options_{std::move(options)}
    , formats_{options_.formats()}
{}

JucePluginHost::~JucePluginHost()
{
    cancelScan();
}

void JucePluginHost::scan(std::vector<std::string> skipFiles, ProgressCallback onProgress, DoneCallback onDone)
{
    if (scanning_) {
        return;
    }
    // Listing the folders reads the disk: it runs on the scan thread, with formats of its own.
    start(
        [factory = options_.formats, skipFiles = std::move(skipFiles)] {
            JucePluginHost::FileList files;
            for (const auto& format : factory()) {
                const auto found = format->searchPathsForPlugins(format->getDefaultLocationsToSearch(), true, false);
                for (const auto& file : found) {
                    if (!std::ranges::contains(skipFiles, text(file))) {
                        files.emplace_back(format->getName(), file);
                    }
                }
            }
            return files;
        },
        std::move(onProgress), std::move(onDone));
}

void JucePluginHost::scanFile(std::string file, DoneCallback onDone)
{
    if (scanning_) {
        return;
    }
    start(
        [factory = options_.formats, file = ::juce::String{file}] {
            JucePluginHost::FileList files;
            for (const auto& format : factory()) {
                if (format->fileMightContainThisPluginType(file)) {
                    files.emplace_back(format->getName(), file);
                }
            }
            return files;
        },
        [](const plugins::ScanProgress&) {},
        [file, onDone = std::move(onDone)](plugins::ScanResult result) {
            if (result.found.empty() && result.failedFiles.empty() && !result.error && !result.cancelled) {
                result.error = Error{.code = ErrorCode::InvalidArgument,
                    .message = "The file is not a plugin of a supported format",
                    .context = file};
            }
            onDone(std::move(result));
        });
}

void JucePluginHost::start(std::function<FileList()> listFiles, ProgressCallback onProgress, DoneCallback onDone)
{
    scanning_ = true;
    const std::weak_ptr<bool> alive = alive_;
    thread_ = std::jthread{[this, alive, listFiles = std::move(listFiles), onProgress = std::move(onProgress),
                               onDone = std::move(onDone)](const std::stop_token& stop) mutable {
        const auto files = listFiles();
        PluginScanClient client{options_.workerExecutable, options_.perPluginTimeout};
        plugins::ScanResult result;
        for (std::size_t index = 0; index < files.size(); ++index) {
            const auto& [formatName, file] = files[index];
            post(alive,
                [onProgress,
                    progress = plugins::ScanProgress{.done = index, .total = files.size(), .current = text(file)}] {
                    onProgress(progress);
                });
            const auto answer =
                client.scan({.formatName = formatName, .file = file}, [&stop] { return stop.stop_requested(); });
            using Outcome = PluginScanClient::Outcome;
            if (answer.outcome == Outcome::Cancelled) {
                result.cancelled = true;
                break;
            }
            if (answer.outcome == Outcome::NotStarted) {
                result.error = Error{.code = ErrorCode::FailedPrecondition,
                    .message = "Could not start the plugin scanner",
                    .context = text(options_.workerExecutable.getFullPathName())};
                break;
            }
            if (answer.outcome != Outcome::Scanned || answer.found.empty()) {
                result.failedFiles.push_back(text(file));
                continue;
            }
            for (const auto& description : answer.found) {
                result.found.push_back(toPluginDescription(description));
            }
        }
        post(alive, [this, onDone = std::move(onDone), result = std::move(result)]() mutable {
            finish();
            onDone(std::move(result));
        });
    }};
}

void JucePluginHost::finish()
{
    thread_ = {}; // the thread has posted its last message: this join is immediate
    scanning_ = false;
}

void JucePluginHost::cancelScan()
{
    alive_ = std::make_shared<bool>(true); // drops every callback already posted
    thread_ = {};                          // requests stop and joins (the worker is killed if it was scanning)
    scanning_ = false;
}

bool JucePluginHost::scanning() const
{
    return scanning_;
}

Expected<std::unique_ptr<plugins::PluginInstance>> JucePluginHost::load(
    const plugins::PluginDescription& description, double sampleRate, std::size_t maxFrames)
{
    ::juce::PluginDescription juceDescription;
    const auto xml = ::juce::parseXML(::juce::String::fromUTF8(description.hostData.c_str()));
    if (xml == nullptr || !juceDescription.loadFromXml(*xml)) {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
            .message = "The plugin description cannot be read; scan again",
            .context = description.name});
    }
    const auto format = std::ranges::find_if(
        formats_, [&](const auto& candidate) { return candidate->getName() == juceDescription.pluginFormatName; });
    if (format == formats_.end() || !(*format)->doesPluginStillExist(juceDescription)) {
        return std::unexpected(Error{
            .code = ErrorCode::NotFound, .message = "The plugin is no longer installed", .context = description.file});
    }
    ::juce::String error;
    auto plugin =
        (*format)->createInstanceFromDescription(juceDescription, sampleRate, static_cast<int>(maxFrames), error);
    if (plugin == nullptr) {
        return std::unexpected(Error{.code = ErrorCode::Internal,
            .message = "The plugin refused to load: " + text(error),
            .context = description.name});
    }
    auto instance = JucePluginInstance::create(std::move(plugin), description);
    if (!instance) {
        return std::unexpected(instance.error());
    }
    return std::unique_ptr<plugins::PluginInstance>{std::move(*instance)};
}

void JucePluginHost::openEditor(plugins::PluginInstance& instance, std::function<void()> onClosedByUser)
{
    if (auto* plugin = dynamic_cast<JucePluginInstance*>(&instance); plugin != nullptr && plugin->hasEditor()) {
        const auto& description = plugin->description();
        windows_.open(plugin->plugin(), ::juce::String::fromUTF8(description.name.c_str()), description.id,
            std::move(onClosedByUser));
    }
}

void JucePluginHost::closeEditor(const plugins::PluginInstance& instance)
{
    if (const auto* plugin = dynamic_cast<const JucePluginInstance*>(&instance); plugin != nullptr) {
        windows_.close(plugin->plugin());
    }
}

bool JucePluginHost::editorOpen(const plugins::PluginInstance& instance) const
{
    const auto* plugin = dynamic_cast<const JucePluginInstance*>(&instance);
    return plugin != nullptr && windows_.isOpen(plugin->plugin());
}

} // namespace gc::adapters
