// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/GainSlider.h"

#include "adapters/juce/ui/Theme.h"

namespace gc::adapters {

namespace {

constexpr double coarseStepDb = 1.0;
constexpr double fineStepDb = 0.1;

} // namespace

GainSlider::GainSlider(const ::juce::String& title)
    : Slider(::juce::Slider::LinearHorizontal, ::juce::Slider::TextBoxRight)
{
    setTitle(title);
    setRange(minimumDb, maximumDb, fineStepDb);
    // Unity gain sits at about two thirds of the travel, where most players leave it.
    setSkewFactorFromMidPoint(-12.0);
    setDoubleClickReturnValue(true, 0.0);
    setTextBoxStyle(::juce::Slider::TextBoxRight, false, theme::smallButtonWidth, theme::controlHeight);
    setValue(0.0, ::juce::dontSendNotification);
    setWantsKeyboardFocus(true);
}

bool GainSlider::keyPressed(const ::juce::KeyPress& key)
{
    const double step = key.getModifiers().isShiftDown() ? fineStepDb : coarseStepDb;
    if (key.isKeyCode(::juce::KeyPress::rightKey) || key.isKeyCode(::juce::KeyPress::upKey)) {
        setValue(getValue() + step, ::juce::sendNotificationSync);
        return true;
    }
    if (key.isKeyCode(::juce::KeyPress::leftKey) || key.isKeyCode(::juce::KeyPress::downKey)) {
        setValue(getValue() - step, ::juce::sendNotificationSync);
        return true;
    }
    return Slider::keyPressed(key);
}

double GainSlider::getValueFromText(const ::juce::String& text)
{
    const auto trimmed = text.trim();
    if (trimmed.startsWithIgnoreCase("-inf")) {
        return minimumDb;
    }
    return trimmed.upToFirstOccurrenceOf("dB", false, true).trim().getDoubleValue();
}

::juce::String GainSlider::getTextFromValue(double value)
{
    if (value <= minimumDb) {
        return "-inf dB";
    }
    return (value > 0.0 ? "+" : "") + ::juce::String{value, 1} + " dB";
}

} // namespace gc::adapters
