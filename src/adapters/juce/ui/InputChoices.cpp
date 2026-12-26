// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/InputChoices.h"

#include <cstdint>

namespace gc::adapters {

namespace {

::juce::String fromUtf8(const std::string& text)
{
    return ::juce::String::fromUTF8(text.data(), static_cast<int>(text.size()));
}

} // namespace

std::vector<Choice<audio::InputSource>> inputChoices(const std::vector<std::string>& inputNames)
{
    std::vector<Choice<audio::InputSource>> choices{{.label = TRANS("No input"), .value = audio::InputSource::none()}};
    for (std::size_t i = 0; i < inputNames.size(); ++i) {
        choices.push_back(
            {.label = fromUtf8(inputNames[i]), .value = audio::InputSource::mono(static_cast<std::uint16_t>(i))});
    }
    for (std::size_t i = 0; i + 1 < inputNames.size(); i += 2) {
        choices.push_back({.label = fromUtf8(inputNames[i]) + " + " + fromUtf8(inputNames[i + 1]),
            .value = audio::InputSource::stereo(static_cast<std::uint16_t>(i), static_cast<std::uint16_t>(i + 1))});
    }
    return choices;
}

std::vector<Choice<audio::OutputPair>> outputChoices(const std::vector<std::string>& outputNames)
{
    std::vector<Choice<audio::OutputPair>> choices;
    if (outputNames.size() == 1) {
        choices.push_back({.label = fromUtf8(outputNames[0]), .value = {.left = 0, .right = 0}});
    }
    for (std::size_t i = 0; i + 1 < outputNames.size(); i += 2) {
        choices.push_back({.label = fromUtf8(outputNames[i]) + " + " + fromUtf8(outputNames[i + 1]),
            .value = {.left = static_cast<std::uint16_t>(i), .right = static_cast<std::uint16_t>(i + 1)}});
    }
    return choices;
}

} // namespace gc::adapters
