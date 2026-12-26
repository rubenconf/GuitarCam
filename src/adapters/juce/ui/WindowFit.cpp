// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/WindowFit.h"

#include <algorithm>

namespace gc::adapters {

namespace {

/// Room for the system's title bar, which lies above the window's bounds. Windows 11 draws it 31 high.
constexpr int titleBarHeight = 32;

} // namespace

WindowFit fitWindow(::juce::Rectangle<int> screen, ::juce::Point<int> preferredSize, ::juce::Point<int> minimumSize)
{
    const auto room = screen.withTrimmedTop(titleBarHeight);
    if (room.isEmpty()) { // no display is known
        return {.scale = 1.0F, .bounds = {preferredSize.x, preferredSize.y}};
    }
    const float scale = std::min({1.0F, static_cast<float>(room.getWidth()) / static_cast<float>(minimumSize.x),
        static_cast<float>(room.getHeight()) / static_cast<float>(minimumSize.y)});
    const auto scaledRoom = (room.toFloat() / scale).toNearestInt();
    return {.scale = scale,
        .bounds = scaledRoom.withSizeKeepingCentre(
            std::clamp(scaledRoom.getWidth(), minimumSize.x, std::max(preferredSize.x, minimumSize.x)),
            std::clamp(scaledRoom.getHeight(), minimumSize.y, std::max(preferredSize.y, minimumSize.y)))};
}

} // namespace gc::adapters
