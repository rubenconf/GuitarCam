// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <map>
#include <memory>
#include <string>

namespace gc::adapters {

/// The plugins' own editor windows: one per plugin, reopened where the
/// player left it during this run, always closed before its plugin is destroyed. Main thread only.
class PluginWindows {
public:
    PluginWindows();
    PluginWindows(const PluginWindows&) = delete;
    PluginWindows& operator=(const PluginWindows&) = delete;
    PluginWindows(PluginWindows&&) = delete;
    PluginWindows& operator=(PluginWindows&&) = delete;
    ~PluginWindows();

    /// Opens (or brings to the front) the editor of `plugin`, titled `title`. `positionKey` remembers where it was.
    /// `onClosedByUser` runs after the player closed the window.
    void open(::juce::AudioPluginInstance& plugin, const ::juce::String& title, const std::string& positionKey,
        std::function<void()> onClosedByUser);
    void close(const ::juce::AudioPluginInstance& plugin);
    void closeAll();
    [[nodiscard]] bool isOpen(const ::juce::AudioPluginInstance& plugin) const;

private:
    class Window;

    void forget(const ::juce::AudioPluginInstance& plugin);

    std::map<const ::juce::AudioPluginInstance*, std::unique_ptr<Window>> windows_;
    std::map<std::string, ::juce::Point<int>> positions_;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true); // close-button callbacks run later; they check it
};

} // namespace gc::adapters
