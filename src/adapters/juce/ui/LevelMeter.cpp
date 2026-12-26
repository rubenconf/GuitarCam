// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/LevelMeter.h"

#include "adapters/juce/ui/Theme.h"

#include <algorithm>
#include <memory>

namespace gc::adapters {

namespace {

constexpr int clipWidth = 44;

/// Position of `db` on the meter, 0 at the floor and 1 at full scale.
float proportion(float db)
{
    return std::clamp(
        (db - application::MeterBallistics::floorDb) / -application::MeterBallistics::floorDb, 0.0F, 1.0F);
}

::juce::Colour levelColour(float db)
{
    if (db >= -3.0F) {
        return theme::meterClip;
    }
    return db >= -12.0F ? theme::meterHot : theme::meterSafe;
}

void paintBar(::juce::Graphics& g, ::juce::Rectangle<float> area, const application::MeterReading& reading)
{
    g.setColour(theme::control);
    g.fillRoundedRectangle(area, theme::radiusControl);
    const auto level = area.withWidth(area.getWidth() * proportion(reading.levelDb));
    g.setColour(levelColour(reading.levelDb));
    g.fillRoundedRectangle(level, theme::radiusControl);
    const float holdX = area.getX() + (area.getWidth() * proportion(reading.holdDb));
    if (reading.holdDb > application::MeterBallistics::floorDb) {
        g.setColour(theme::textPrimary);
        g.fillRect(::juce::Rectangle<float>{holdX - 1.0F, area.getY(), 2.0F, area.getHeight()});
    }
}

class LevelValue final : public ::juce::AccessibilityTextValueInterface {
public:
    explicit LevelValue(const LevelMeter& meter)
        : meter_(meter)
    {}

    [[nodiscard]] bool isReadOnly() const override { return true; }
    [[nodiscard]] ::juce::String getCurrentValueAsString() const override { return meter_.levelText(); }
    void setValueAsString(const ::juce::String& /*value*/) override {}

private:
    const LevelMeter& meter_;
};

} // namespace

LevelMeter::LevelMeter()
{
    setTitle(TRANS("Level"));
}

void LevelMeter::setReadings(const application::MeterReading& left, const application::MeterReading& right)
{
    if (left == left_ && right == right_) {
        return;
    }
    left_ = left;
    right_ = right;
    repaint();
}

void LevelMeter::paint(::juce::Graphics& g)
{
    auto area = getLocalBounds().toFloat();
    const bool clipped = left_.clipped || right_.clipped;
    auto clipArea = area.removeFromRight(static_cast<float>(clipWidth));
    area.removeFromRight(static_cast<float>(theme::space2));

    const float barHeight = (area.getHeight() - static_cast<float>(theme::space1)) / 2.0F;
    paintBar(g, area.removeFromTop(barHeight), left_);
    area.removeFromTop(static_cast<float>(theme::space1));
    paintBar(g, area.removeFromTop(barHeight), right_);

    g.setColour(clipped ? theme::meterClip : theme::control);
    g.fillRoundedRectangle(clipArea, theme::radiusControl);
    g.setColour(clipped ? theme::surface : theme::textSecondary);
    g.setFont(::juce::Font{theme::captionFont()});
    g.drawText(TRANS("CLIP"), clipArea, ::juce::Justification::centred);
}

std::unique_ptr<::juce::AccessibilityHandler> LevelMeter::createAccessibilityHandler()
{
    return std::make_unique<::juce::AccessibilityHandler>(*this, ::juce::AccessibilityRole::progressBar,
        ::juce::AccessibilityActions{}, ::juce::AccessibilityHandler::Interfaces{std::make_unique<LevelValue>(*this)});
}

::juce::String LevelMeter::levelText() const
{
    const float db = std::max(left_.levelDb, right_.levelDb);
    const auto level =
        db <= application::MeterBallistics::floorDb ? TRANS("silent") : ::juce::String{::juce::roundToInt(db)} + " dB";
    return left_.clipped || right_.clipped ? level + ", " + TRANS("clipping") : level;
}

} // namespace gc::adapters
