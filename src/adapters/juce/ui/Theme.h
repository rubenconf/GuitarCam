// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::adapters::theme {

// Design tokens (dark theme). Components use only these; never hard-coded values.
// WCAG 2.2 contrast ratios, measured against `surface` / `surfaceRaised`:
//   textPrimary 16.3 / 14.3 · textSecondary 8.2 / 7.2 · accent 6.3 / 5.5 · warning 9.8 / 8.6 · surface on accent 6.3.
//   recording 5.9 / 5.2; surface on recording 5.9; surface on textPrimary 16.3.
//   On `control`: textPrimary 11.3 · textSecondary 5.7 · accent 4.3.
//   Meters (non-text, ≥ 3:1): meterSafe 8.8 / 7.8 · meterHot 9.8 / 8.6 · meterClip 5.9 / 5.2; surface on meterClip 5.9.
inline const ::juce::Colour surface{0xff15171c};       ///< window background
inline const ::juce::Colour surfaceRaised{0xff20232a}; ///< panels, fields, menus
inline const ::juce::Colour control{0xff30343d};       ///< fill of buttons, lists, fields and tracks
inline const ::juce::Colour textPrimary{0xfff2f4f7};   ///< body text, headings
inline const ::juce::Colour textSecondary{0xffa8b0bd}; ///< supporting text, outlines
inline const ::juce::Colour accent{0xff4c9aff};        ///< selection, primary action fill
inline const ::juce::Colour warning{0xffffb020};       ///< problems the user can fix (always with text)
inline const ::juce::Colour recording{0xffff5c5c};     ///< the Record button and the running take (always with text)
inline const ::juce::Colour meterSafe{0xff3ecf6e};     ///< level below -12 dBFS
inline const ::juce::Colour meterHot{0xffffb020};      ///< level from -12 to -3 dBFS
inline const ::juce::Colour meterClip{0xffff5c5c};     ///< level above -3 dBFS and the CLIP indicator

// Controls: one height and two button widths in the whole app; a fill instead of a border. The only coloured button
// is the one that records (and a toggle while it is on).
inline constexpr int controlHeight = 32;
inline constexpr int buttonWidth = 140;     ///< a command with two or three words
inline constexpr int smallButtonWidth = 72; ///< one word, inside a row

// Spacing on the 4-px grid.
inline constexpr int space1 = 4;
inline constexpr int space2 = 8;
inline constexpr int space4 = 16;
inline constexpr int space6 = 24;

inline constexpr float radiusControl = 8.0F; ///< corner radius of controls and meter bars
inline constexpr float radiusPanel = 10.0F;  ///< corner radius of panels and banners

/// Embedded font family: Inter 4.1 variable font (SIL OFL 1.1, `resources/fonts/`); each style is one of its
/// named instances, e.g. "Regular" or "SemiBold".
inline constexpr const char* fontFamily = "Inter Variable";

[[nodiscard]] ::juce::FontOptions captionFont();   ///< 12 pt SemiBold
[[nodiscard]] ::juce::FontOptions bodyFont();      ///< 14 pt Regular
[[nodiscard]] ::juce::FontOptions labelFont();     ///< 16 pt SemiBold
[[nodiscard]] ::juce::FontOptions headingFont();   ///< 20 pt SemiBold
[[nodiscard]] ::juce::FontOptions timerFont();     ///< 32 pt SemiBold: the take's time, read from 2 m away
[[nodiscard]] ::juce::FontOptions countdownFont(); ///< 160 pt SemiBold: the countdown over the camera

/// The shape of every control: a filled rounded rectangle, with a ring while it has the keyboard focus.
void paintControl(::juce::Graphics& g, ::juce::Rectangle<int> bounds, ::juce::Colour fill, bool focused);

/// Look and feel for the whole app: theme colours, flat controls without borders (the one with keyboard focus has a
/// ring), and the embedded Inter typefaces as the default sans-serif font. Install it with
/// `juce::Desktop::setDefaultLookAndFeel` before creating any window, and uninstall it before it is destroyed.
class LookAndFeel final : public ::juce::LookAndFeel_V4 {
public:
    LookAndFeel();

    void drawButtonBackground(::juce::Graphics& g, ::juce::Button& button, const ::juce::Colour& background,
        bool highlighted, bool down) override;
    ::juce::Font getTextButtonFont(::juce::TextButton& button, int height) override;
    void drawComboBox(::juce::Graphics& g, int width, int height, bool down, int buttonX, int buttonY, int buttonWidth,
        int buttonHeight, ::juce::ComboBox& box) override;
    void drawLinearSlider(::juce::Graphics& g, int x, int y, int width, int height, float position, float minimum,
        float maximum, ::juce::Slider::SliderStyle style, ::juce::Slider& slider) override;
    void positionComboBoxText(::juce::ComboBox& box, ::juce::Label& label) override;
    ::juce::Font getComboBoxFont(::juce::ComboBox& box) override;
    ::juce::BorderSize<int> getLabelBorderSize(::juce::Label& label) override;

private:
    ::juce::Typeface::Ptr inter_;
};

} // namespace gc::adapters::theme
