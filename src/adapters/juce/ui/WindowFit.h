// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::adapters {

/// Where the main window opens so that all of it, the title bar too, is on the screen.
struct WindowFit {
    /// Scale for the whole app: 1, or less when even the smallest window is larger than the screen (a Full HD
    /// laptop at 200 %).
    float scale{1.0F};
    /// The window's content, in units of that scale.
    ::juce::Rectangle<int> bounds;
};

/// `screen` is the part of the display that windows may use, at scale 1.
[[nodiscard]] WindowFit fitWindow(
    ::juce::Rectangle<int> screen, ::juce::Point<int> preferredSize, ::juce::Point<int> minimumSize);

} // namespace gc::adapters
