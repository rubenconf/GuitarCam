// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <juce_core/juce_core.h>

#include <filesystem>

namespace gc::adapters {

/// Lossless conversions between `std::filesystem::path` and `juce::File`, through UTF-8.
[[nodiscard]] std::filesystem::path toPath(const ::juce::File& file);
[[nodiscard]] ::juce::File toFile(const std::filesystem::path& path);

} // namespace gc::adapters
