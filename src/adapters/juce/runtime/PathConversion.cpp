// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/runtime/PathConversion.h"

#include <string>

namespace gc::adapters {

std::filesystem::path toPath(const ::juce::File& file)
{
    const auto utf8 = file.getFullPathName().toUTF8();
    // JUCE hands out UTF-8 as char; reading it as char8_t is allowed (char8_t may alias any byte).
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
    return std::filesystem::path{std::u8string{reinterpret_cast<const char8_t*>(utf8.getAddress())}};
}

::juce::File toFile(const std::filesystem::path& path)
{
    const auto utf8 = path.u8string();
    return ::juce::File{::juce::String::fromUTF8(utf8.c_str(), static_cast<int>(utf8.size()))};
}

} // namespace gc::adapters
