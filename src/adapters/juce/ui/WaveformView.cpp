// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/WaveformView.h"

#include "adapters/juce/ui/RecordingText.h"
#include "adapters/juce/ui/Theme.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace gc::adapters {

namespace {

constexpr double arrowStepSeconds = 1.0;
constexpr double pageStepSeconds = 10.0;
constexpr int markWidth = 2;

} // namespace

WaveformView::WaveformView()
    : Slider(::juce::Slider::LinearBar, ::juce::Slider::NoTextBox)
{
    setTitle(TRANS("Start of the song"));
    setTooltip(TRANS("Where Play and Record start: click, or use the arrow keys (1 s) and Page Up/Down (10 s)"));
    setChangeNotificationOnlyOnRelease(true); // a song that plays jumps once, not all along the way
    setScrollWheelEnabled(false);
    setWantsKeyboardFocus(true);
    setRange(0.0, 1.0);
}

void WaveformView::show(
    std::shared_ptr<const std::vector<float>> waveform, double duration, double playhead, double position)
{
    if (waveform != waveform_) {
        waveform_ = std::move(waveform);
        setRange(0.0, std::max(duration, arrowStepSeconds));
        repaint();
    }
    if (!isMouseButtonDown() && getValue() != playhead) {
        setValue(playhead, ::juce::dontSendNotification);
    }
    if (xOf(position) != xOf(position_)) {
        repaint();
    }
    position_ = position;
}

int WaveformView::xOf(double seconds) const
{
    return ::juce::roundToInt(getPositionOfValue(std::clamp(seconds, getMinimum(), getMaximum())));
}

void WaveformView::paint(::juce::Graphics& g)
{
    const auto area = getLocalBounds();
    theme::paintControl(g, area, theme::control, hasKeyboardFocus(false));
    if (waveform_ == nullptr || waveform_->empty()) {
        return;
    }
    const auto& levels = *waveform_;
    const float alpha = isEnabled() ? 1.0F : 0.6F;
    const int played = xOf(position_);
    const auto columnAt = [&](int x) {
        const auto index = static_cast<std::size_t>(x) * levels.size() / static_cast<std::size_t>(area.getWidth());
        return levels.begin() + static_cast<std::ptrdiff_t>(std::min(index, levels.size() - 1));
    };
    for (int x = markWidth; x < area.getWidth() - markWidth; ++x) {
        const auto first = columnAt(x);
        const float level = *std::max_element(first, std::max(first + 1, columnAt(x + 1)));
        const int height = std::max(
            1, ::juce::roundToInt(std::min(level, 1.0F) * static_cast<float>(area.getHeight() - theme::space2)));
        g.setColour((x < played ? theme::textPrimary : theme::textSecondary).withMultipliedAlpha(alpha));
        g.fillRect(x, (area.getHeight() - height) / 2, 1, height);
    }
    // The playhead is what the player sets; while the song plays, the bright part shows how far it is.
    g.setColour(theme::accent.withMultipliedAlpha(alpha));
    g.fillRect(area.withWidth(markWidth).withX(std::min(xOf(getValue()), area.getWidth() - markWidth)));
}

bool WaveformView::keyPressed(const ::juce::KeyPress& key)
{
    const auto moveBy = [this](double seconds) {
        setValue(getValue() + seconds, ::juce::sendNotificationSync);
        return true;
    };
    if (key.isKeyCode(::juce::KeyPress::rightKey) || key.isKeyCode(::juce::KeyPress::upKey)) {
        return moveBy(arrowStepSeconds);
    }
    if (key.isKeyCode(::juce::KeyPress::leftKey) || key.isKeyCode(::juce::KeyPress::downKey)) {
        return moveBy(-arrowStepSeconds);
    }
    if (key.isKeyCode(::juce::KeyPress::pageDownKey)) {
        return moveBy(pageStepSeconds);
    }
    if (key.isKeyCode(::juce::KeyPress::pageUpKey)) {
        return moveBy(-pageStepSeconds);
    }
    if (key.isKeyCode(::juce::KeyPress::homeKey)) {
        return moveBy(-getMaximum());
    }
    return false;
}

::juce::String WaveformView::getTextFromValue(double value)
{
    return describeElapsed(value);
}

} // namespace gc::adapters
