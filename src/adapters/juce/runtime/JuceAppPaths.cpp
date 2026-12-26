// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/runtime/JuceAppPaths.h"

#include "adapters/juce/runtime/PathConversion.h"

#include <juce_core/juce_core.h>

namespace gc::adapters {

std::filesystem::path JuceAppPaths::dataDirectory() const
{
    return toPath(
        ::juce::File::getSpecialLocation(::juce::File::userApplicationDataDirectory).getChildFile("GuitarCam"));
}

std::filesystem::path JuceAppPaths::defaultTakesDirectory() const
{
    return toPath(::juce::File::getSpecialLocation(::juce::File::userMoviesDirectory).getChildFile("GuitarCam"));
}

} // namespace gc::adapters
