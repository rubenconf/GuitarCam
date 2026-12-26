// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>

namespace {

namespace theme = gc::adapters::theme;

/// WCAG 2.2 relative luminance of an sRGB colour.
double luminance(juce::Colour colour)
{
    const auto linear = [](juce::uint8 channel) {
        const double c = channel / 255.0;
        return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    return (0.2126 * linear(colour.getRed())) + (0.7152 * linear(colour.getGreen())) +
        (0.0722 * linear(colour.getBlue()));
}

double contrast(juce::Colour a, juce::Colour b)
{
    const double la = luminance(a);
    const double lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

} // namespace

TEST_CASE("Theme text and accent colours meet WCAG AA contrast on every surface", "[juce_ui][accessibility]")
{
    const auto background = GENERATE(theme::surface, theme::surfaceRaised);

    CHECK(contrast(theme::textPrimary, background) >= 4.5);
    CHECK(contrast(theme::textSecondary, background) >= 4.5);
    CHECK(contrast(theme::accent, background) >= 3.0);
    CHECK(contrast(theme::warning, background) >= 4.5);
    CHECK(contrast(theme::meterSafe, background) >= 3.0);
    CHECK(contrast(theme::meterHot, background) >= 3.0);
    CHECK(contrast(theme::meterClip, background) >= 3.0);
    CHECK(contrast(theme::surface, theme::meterClip) >= 4.5);
    CHECK(contrast(theme::surface, theme::accent) >= 4.5);
    CHECK(contrast(theme::recording, background) >= 4.5);
    CHECK(contrast(theme::surface, theme::recording) >= 4.5);
    CHECK(contrast(theme::surface, theme::textPrimary) >= 4.5);
    CHECK(contrast(theme::textPrimary, theme::control) >= 4.5);
    CHECK(contrast(theme::textSecondary, theme::control) >= 4.5);
    CHECK(contrast(theme::accent, theme::control) >= 3.0);
}

TEST_CASE("Theme fonts resolve to instances of the embedded Inter variable font", "[juce_ui]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    const theme::LookAndFeel lookAndFeel;

    const juce::Font body{theme::bodyFont()};
    const juce::Font heading{theme::headingFont()};
    const juce::Font headingSizeRegular{theme::bodyFont().withPointHeight(theme::headingFont().getPointHeight())};

    REQUIRE(body.getTypefacePtr() != nullptr);
    REQUIRE(heading.getTypefacePtr() != nullptr);
    CHECK(body.getTypefacePtr()->getName() == theme::fontFamily);
    CHECK(heading.getTypefacePtr()->getName() == theme::fontFamily);

    // The SemiBold instance has heavier, wider glyphs than Regular at the same size.
    const juce::String sample{"GuitarCam"};
    CHECK(juce::GlyphArrangement::getStringWidth(heading, sample) >
        juce::GlyphArrangement::getStringWidth(headingSizeRegular, sample));
}
