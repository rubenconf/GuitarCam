// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <optional>

namespace gc::adapters::scanprotocol {

/// One scan request from the app to its scanner worker.
struct Request {
    ::juce::String formatName;
    ::juce::String file;
};

[[nodiscard]] ::juce::MemoryBlock encodeRequest(const Request& request);
[[nodiscard]] Request decodeRequest(const ::juce::MemoryBlock& message);

/// The answer: the descriptions found in the file (none when the plugin refused to load), as XML text.
[[nodiscard]] ::juce::MemoryBlock encodeResponse(const ::juce::OwnedArray<::juce::PluginDescription>& found);
/// Null when the message is not a valid response.
[[nodiscard]] std::optional<std::vector<::juce::PluginDescription>> decodeResponse(const ::juce::MemoryBlock& message);

} // namespace gc::adapters::scanprotocol
