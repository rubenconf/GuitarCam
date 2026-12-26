// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/WindowFit.h"

#include <catch2/catch_test_macros.hpp>

namespace {

constexpr juce::Point<int> preferred{1280, 820};
constexpr juce::Point<int> minimum{1180, 640};

gc::adapters::WindowFit fit(juce::Rectangle<int> screen)
{
    return gc::adapters::fitWindow(screen, preferred, minimum);
}

} // namespace

TEST_CASE("The main window opens at its preferred size, centred, when the screen has room", "[ui][window]")
{
    const auto window = fit({0, 0, 1920, 1032}); // Full HD at 100 % without the taskbar
    CHECK(window.scale == 1.0F);
    CHECK(window.bounds == juce::Rectangle<int>{320, 122, 1280, 820});
}

TEST_CASE("The main window opens smaller on a Full HD laptop at 150 %", "[ui][window]")
{
    const juce::Rectangle<int> screen{0, 0, 1280, 672};
    const auto window = fit(screen);
    CHECK(window.scale == 1.0F);
    CHECK(window.bounds == juce::Rectangle<int>{0, 32, 1280, 640});
    CHECK(screen.contains(window.bounds));
}

TEST_CASE("The app is drawn smaller when the smallest window does not fit", "[ui][window]")
{
    const juce::Rectangle<int> screen{0, 0, 960, 492}; // Full HD at 200 %
    const auto window = fit(screen);
    CHECK(window.scale < 1.0F);
    CHECK(window.bounds.getWidth() >= minimum.x);
    CHECK(window.bounds.getHeight() >= minimum.y);
    const auto onScreen = window.bounds.toFloat() * window.scale;
    CHECK(screen.toFloat().expanded(1.0F).contains(onScreen));
    CHECK(onScreen.getY() >= 31.0F); // below the title bar
}

TEST_CASE("The main window opens on a screen that does not start at the origin", "[ui][window]")
{
    const juce::Rectangle<int> screen{80, 40, 1840, 1040}; // taskbars at the left and the top
    CHECK(screen.contains(fit(screen).bounds));
}

TEST_CASE("The main window keeps its preferred size when no display is known", "[ui][window]")
{
    const auto window = fit({});
    CHECK(window.scale == 1.0F);
    CHECK(window.bounds == juce::Rectangle<int>{0, 0, 1280, 820});
}
