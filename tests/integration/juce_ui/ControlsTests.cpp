// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/GainSlider.h"
#include "adapters/juce/ui/InputChoices.h"
#include "adapters/juce/ui/LevelMeter.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <string>
#include <vector>

using gc::audio::InputSource;

TEST_CASE("Input choices offer none, each input and neighbouring stereo pairs", "[juce_ui]")
{
    const auto choices = gc::adapters::inputChoices({"In 1", "In 2", "In 3"});

    REQUIRE(choices.size() == 5);
    CHECK(choices[0].value == InputSource::none());
    CHECK(choices[1].label == "In 1");
    CHECK(choices[3].value == InputSource::mono(2));
    CHECK(choices[4].label == "In 1 + In 2");
    CHECK(choices[4].value == InputSource::stereo(0, 1));
}

TEST_CASE("Output choices offer pairs, or the single output of a mono device", "[juce_ui]")
{
    const auto pairs = gc::adapters::outputChoices({"Out 1", "Out 2", "Out 3", "Out 4"});
    const auto single = gc::adapters::outputChoices({"Speaker"});

    REQUIRE(pairs.size() == 2);
    CHECK(pairs[1].label == "Out 3 + Out 4");
    CHECK(pairs[1].value == gc::audio::OutputPair{.left = 2, .right = 3});
    REQUIRE(single.size() == 1);
    CHECK(single[0].value == gc::audio::OutputPair{.left = 0, .right = 0});
    CHECK(gc::adapters::outputChoices({}).empty());
}

TEST_CASE("The gain slider shows and reads dB, with -inf at the bottom", "[juce_ui]")
{
    const juce::ScopedJuceInitialiser_GUI gui; // components repaint through the message manager
    gc::adapters::GainSlider slider{"Volume"};

    CHECK(slider.getTextFromValue(0.0) == "0.0 dB");
    CHECK(slider.getTextFromValue(3.5) == "+3.5 dB");
    CHECK(slider.getTextFromValue(-12.26) == "-12.3 dB");
    CHECK(slider.getTextFromValue(gc::adapters::GainSlider::minimumDb) == "-inf dB");
    CHECK(slider.getValueFromText("-6 dB") == -6.0);
    CHECK(slider.getValueFromText(" -inf ") == gc::adapters::GainSlider::minimumDb);
}

TEST_CASE("The gain slider moves 1 dB per arrow key and 0.1 dB with Shift", "[juce_ui]")
{
    const juce::ScopedJuceInitialiser_GUI gui; // components repaint through the message manager
    gc::adapters::GainSlider slider{"Volume"};

    slider.keyPressed(juce::KeyPress{juce::KeyPress::upKey});
    slider.keyPressed(juce::KeyPress{juce::KeyPress::downKey, juce::ModifierKeys::shiftModifier, 0});

    CHECK_THAT(slider.getValue(), Catch::Matchers::WithinAbs(0.9, 1e-9));
}

TEST_CASE("The level meter tells screen readers its level in dB", "[juce_ui][accessibility]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    gc::adapters::LevelMeter meter;
    const gc::application::MeterReading quiet{};
    const gc::application::MeterReading loud{.levelDb = -6.2F, .holdDb = -6.0F, .clipped = false};
    const gc::application::MeterReading clipping{.levelDb = 0.0F, .holdDb = 0.0F, .clipped = true};

    meter.setReadings(quiet, quiet);
    CHECK(meter.levelText() == "silent");
    meter.setReadings(loud, quiet);
    CHECK(meter.levelText() == "-6 dB");
    meter.setReadings(loud, clipping);
    CHECK(meter.levelText() == "0 dB, clipping");
}
