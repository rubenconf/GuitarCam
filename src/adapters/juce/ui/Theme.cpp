// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/Theme.h"

#include <GuitarCamFonts.h>

namespace gc::adapters::theme {

::juce::FontOptions bodyFont()
{
    return ::juce::FontOptions{}.withName(fontFamily).withStyle("Regular").withPointHeight(14.0F);
}

::juce::FontOptions captionFont()
{
    return ::juce::FontOptions{}.withName(fontFamily).withStyle("SemiBold").withPointHeight(12.0F);
}

::juce::FontOptions labelFont()
{
    return ::juce::FontOptions{}.withName(fontFamily).withStyle("SemiBold").withPointHeight(16.0F);
}

::juce::FontOptions headingFont()
{
    return ::juce::FontOptions{}.withName(fontFamily).withStyle("SemiBold").withPointHeight(20.0F);
}

::juce::FontOptions timerFont()
{
    return ::juce::FontOptions{}.withName(fontFamily).withStyle("SemiBold").withPointHeight(32.0F);
}

::juce::FontOptions countdownFont()
{
    return ::juce::FontOptions{}.withName(fontFamily).withStyle("SemiBold").withPointHeight(160.0F);
}

namespace {

constexpr float focusRing = 2.0F;
constexpr int arrowWidth = 10;
constexpr int primaryHeight = 44; // from this height on, a button is the main one of its panel

} // namespace

void paintControl(::juce::Graphics& g, ::juce::Rectangle<int> bounds, ::juce::Colour fill, bool focused)
{
    g.setColour(fill);
    g.fillRoundedRectangle(bounds.toFloat(), radiusControl);
    if (focused) {
        g.setColour(textPrimary);
        g.drawRoundedRectangle(bounds.toFloat().reduced(focusRing / 2.0F), radiusControl, focusRing);
    }
}

LookAndFeel::LookAndFeel()
    // Registering the font makes every named instance available by family and style while we hold it.
    : inter_(::juce::Typeface::createSystemTypefaceFor(
          gc_fonts::InterVariable_ttf, static_cast<size_t>(gc_fonts::InterVariable_ttfSize)))
{
    setColourScheme({surface, control, surfaceRaised, ::juce::Colours::transparentBlack, textPrimary, accent, surface,
        accent, textPrimary});
    setColour(::juce::Slider::backgroundColourId, control);
    setColour(::juce::Slider::thumbColourId, textPrimary);
    setDefaultSansSerifTypefaceName(fontFamily);
}

void LookAndFeel::drawButtonBackground(
    ::juce::Graphics& g, ::juce::Button& button, const ::juce::Colour& background, bool highlighted, bool down)
{
    const auto fill = background.withMultipliedAlpha(button.isEnabled() ? 1.0F : 0.4F);
    const float contrast = down ? 0.2F : 0.08F;
    paintControl(g, button.getLocalBounds(), highlighted || down ? fill.contrasting(contrast) : fill,
        button.hasKeyboardFocus(false));
}

::juce::Font LookAndFeel::getTextButtonFont(::juce::TextButton& /*button*/, int height)
{
    return ::juce::Font{height >= primaryHeight ? labelFont() : bodyFont()};
}

void LookAndFeel::drawComboBox(::juce::Graphics& g, int width, int height, bool /*down*/, int /*buttonX*/,
    int /*buttonY*/, int /*buttonWidth*/, int /*buttonHeight*/, ::juce::ComboBox& box)
{
    const float alpha = box.isEnabled() ? 1.0F : 0.4F;
    paintControl(g, {width, height}, control.withMultipliedAlpha(alpha), box.hasKeyboardFocus(false));
    const auto arrow = ::juce::Rectangle<int>{width, height}
                           .removeFromRight(arrowWidth + (2 * space2))
                           .withSizeKeepingCentre(arrowWidth, arrowWidth / 2)
                           .toFloat();
    ::juce::Path path;
    path.startNewSubPath(arrow.getTopLeft());
    path.lineTo(arrow.getCentreX(), arrow.getBottom());
    path.lineTo(arrow.getTopRight());
    g.setColour(textSecondary.withMultipliedAlpha(alpha));
    g.strokePath(path, ::juce::PathStrokeType{2.0F});
}

void LookAndFeel::drawLinearSlider(::juce::Graphics& g, int x, int y, int width, int height, float position,
    float minimum, float maximum, ::juce::Slider::SliderStyle style, ::juce::Slider& slider)
{
    if (slider.hasKeyboardFocus(false)) {
        const auto fader = slider.getLocalBounds().withTrimmedRight(slider.getTextBoxWidth());
        paintControl(g, fader, ::juce::Colours::transparentBlack, true);
    }
    LookAndFeel_V4::drawLinearSlider(g, x, y, width, height, position, minimum, maximum, style, slider);
}

void LookAndFeel::positionComboBoxText(::juce::ComboBox& box, ::juce::Label& label)
{
    label.setBounds(box.getLocalBounds().withTrimmedRight(arrowWidth + (2 * space2)));
    label.setFont(getComboBoxFont(box));
}

::juce::Font LookAndFeel::getComboBoxFont(::juce::ComboBox& /*box*/)
{
    return ::juce::Font{bodyFont()};
}

/// Labels start exactly where the controls under them start; the text inside a list is indented, also its placeholder.
::juce::BorderSize<int> LookAndFeel::getLabelBorderSize(::juce::Label& label)
{
    const bool insideList = dynamic_cast<::juce::ComboBox*>(label.getParentComponent()) != nullptr;
    return {0, insideList ? space2 : 0, 0, 0};
}

} // namespace gc::adapters::theme
