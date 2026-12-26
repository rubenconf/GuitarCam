// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "support/QuietAbort.h"
#include "support/TestJucePlugin.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>
#include <vector>

namespace gc::test {

/// A plugin format for scanner tests: every `<name>.fake` file is a plugin, except that scanning `crash*.fake` crashes
/// the process, `hang*.fake` never returns and `empty*.fake` holds no plugin. Instances are `TestJucePlugin`s.
class FakePluginFormat final : public juce::AudioPluginFormat {
public:
    explicit FakePluginFormat(const juce::FileSearchPath& folders = {})
        : folders_{folders}
    {}

    [[nodiscard]] juce::String getName() const override { return "Fake"; }

    void findAllTypesForFile(juce::OwnedArray<juce::PluginDescription>& results, const juce::String& file) override
    {
        const auto name = juce::File{file}.getFileNameWithoutExtension();
        if (name.startsWith("crash")) {
            quietAbort();
        }
        if (name.startsWith("hang")) {
            for (;;) {
                juce::Thread::sleep(1'000);
            }
        }
        if (name.startsWith("empty")) {
            return;
        }
        auto owned = std::make_unique<juce::PluginDescription>();
        auto* description = owned.get();
        results.add(std::move(owned));
        description->name = name;
        description->pluginFormatName = getName();
        description->manufacturerName = "Fake Vendor";
        description->version = "1.0";
        description->fileOrIdentifier = file;
        description->uniqueId = description->deprecatedUid = name.hashCode();
        description->isInstrument = name.startsWith("synth");
        description->numInputChannels = description->isInstrument ? 0 : 2;
        description->numOutputChannels = 2;
    }

    bool fileMightContainThisPluginType(const juce::String& file) override { return file.endsWith(".fake"); }
    juce::String getNameOfPluginFromIdentifier(const juce::String& file) override
    {
        return juce::File{file}.getFileNameWithoutExtension();
    }
    bool pluginNeedsRescanning(const juce::PluginDescription& /*description*/) override { return false; }
    bool doesPluginStillExist(const juce::PluginDescription& description) override
    {
        return juce::File{description.fileOrIdentifier}.existsAsFile();
    }
    [[nodiscard]] bool canScanForPlugins() const override { return true; }
    [[nodiscard]] bool isTrivialToScan() const override { return false; }

    juce::StringArray searchPathsForPlugins(
        const juce::FileSearchPath& folders, bool recursive, bool /*allowAsynchronous*/) override
    {
        juce::StringArray files;
        for (int i = 0; i < folders.getNumPaths(); ++i) {
            if (folders[i].isDirectory()) {
                for (const auto& file : folders[i].findChildFiles(juce::File::findFiles, recursive, "*.fake")) {
                    files.add(file.getFullPathName());
                }
            }
        }
        files.sort(false);
        return files;
    }
    juce::FileSearchPath getDefaultLocationsToSearch() override { return folders_; }
    [[nodiscard]] bool requiresUnblockedMessageThreadDuringCreation(
        const juce::PluginDescription& /*description*/) const override
    {
        return false;
    }

private:
    void createPluginInstance(const juce::PluginDescription& /*description*/, double /*sampleRate*/, int /*blockSize*/,
        PluginCreationCallback callback) override
    {
        callback(std::make_unique<TestJucePlugin>(std::vector{plugins::Layout{.inputs = 2, .outputs = 2}}), {});
    }

    juce::FileSearchPath folders_;
};

} // namespace gc::test
