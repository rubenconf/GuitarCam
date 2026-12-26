// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/VideoView.h"

#include "adapters/juce/ui/CameraText.h"
#include "adapters/juce/ui/RecordingText.h"
#include "adapters/juce/ui/Theme.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>

namespace gc::adapters {

namespace {

constexpr int refreshHz = 30;
constexpr int lineHeight = 24;
constexpr int messageWidth = 460;
constexpr int largestCode = 360;
constexpr int overlayHeight = 28;
const ::juce::Colour screenColour{0xff000000};
const ::juce::Colour overlayBackground{0xcc000000};
const ::juce::Colour countdownShade{0x99000000}; // the player still sees the framing through it

void styleLabel(
    ::juce::Label& label, const ::juce::FontOptions& font, ::juce::Colour colour, ::juce::Justification justification)
{
    label.setFont(::juce::Font{font});
    label.setColour(::juce::Label::textColourId, colour);
    label.setJustificationType(justification);
}

} // namespace

VideoView::VideoView(application::AppActions& actions, video::FrameBuffer& preview)
    : actions_(actions)
    , preview_(preview)
{
    setTitle(TRANS("Camera"));
    setComponentID("video");
    setFocusContainerType(::juce::Component::FocusContainerType::focusContainer);

    heading_.setText(TRANS("Camera"), ::juce::dontSendNotification);
    styleLabel(heading_, theme::labelFont(), theme::textPrimary, ::juce::Justification::centredLeft);
    addAndMakeVisible(heading_);
    styleLabel(details_, theme::bodyFont(), theme::textSecondary, ::juce::Justification::centredLeft);
    addAndMakeVisible(details_);

    choose_.setComponentID("chooseCamera");
    choose_.setButtonText(TRANS("Choose camera..."));
    choose_.onClick = [this] { actions_.openCameraPicker(); };
    addAndMakeVisible(choose_);

    turnOff_.setComponentID("turnOffCamera");
    turnOff_.setButtonText(TRANS("Turn off"));
    turnOff_.onClick = [this] { actions_.turnOffCamera(); };
    addChildComponent(turnOff_);

    styleLabel(messageHeading_, theme::labelFont(), theme::textPrimary, ::juce::Justification::centred);
    messageHeading_.setComponentID("cameraMessage");
    addChildComponent(messageHeading_);
    styleLabel(message_, theme::bodyFont(), theme::textSecondary, ::juce::Justification::centredTop);
    addChildComponent(message_);
    retry_.setComponentID("retryCamera");
    retry_.setButtonText(TRANS("Retry"));
    retry_.onClick = [this] { actions_.retryCamera(); };
    addChildComponent(retry_);

    addChildComponent(phoneCode_);

    startTimerHz(refreshHz);
}

VideoView::~VideoView()
{
    stopTimer();
}

void VideoView::show(const application::AppState& state)
{
    const auto& camera = state.camera;
    running_ = camera.status == application::CameraStatus::Running;
    details_.setText(camera.status == application::CameraStatus::Off
            ? ::juce::String{}
            : ::juce::String::fromUTF8(camera.deviceName.c_str()) +
                (camera.mode && !camera.phone ? utf8(middleDot) + describeSize(*camera.mode) : ::juce::String{}),
        ::juce::dontSendNotification);
    lockWhileRecording(choose_, state, TRANS("Choose the camera and how it films"));
    lockWhileRecording(turnOff_, state, TRANS("Stop the camera; GuitarCam records sound only"));
    lockWhileRecording(retry_, state, TRANS("Start the chosen camera again"));
    turnOff_.setVisible(camera.status != application::CameraStatus::Off);

    const auto message = describeCamera(camera);
    const bool hasMessage =
        message.heading.isNotEmpty() && !state.recording.countdownLeft; // the number takes its place
    messageHeading_.setText(message.heading, ::juce::dontSendNotification);
    message_.setText(message.message, ::juce::dontSendNotification);
    messageHeading_.setVisible(hasMessage);
    message_.setVisible(hasMessage);
    retry_.setVisible(hasMessage && message.offerRetry);
    const bool showsCode = hasMessage && camera.status == application::CameraStatus::WaitingForPhone && camera.phone;
    if (showsCode) {
        phoneCode_.show(camera.phone->address.code);
    }
    if (showsCode != phoneCode_.isVisible()) {
        phoneCode_.setVisible(showsCode);
        resized();
    }
    if (hasMessage && message.heading != announced_ && camera.status != application::CameraStatus::Off &&
        getAccessibilityHandler() != nullptr) {
        ::juce::AccessibilityHandler::postAnnouncement(
            message.heading + ". " + message.message, ::juce::AccessibilityHandler::AnnouncementPriority::medium);
    }
    announced_ = message.heading;

    const auto overlay = advice_.next(camera, ::juce::Time::getMillisecondCounterHiRes() / 1000.0);
    if (overlay.text != overlay_ || overlay.slow != overlaySlow_) {
        overlay_ = overlay.text;
        overlaySlow_ = overlay.slow;
        repaint(screen_);
    }
    if (state.recording.countdownLeft != countdown_) {
        countdown_ = state.recording.countdownLeft;
        repaint(screen_);
    }
    if (!running_ && picture_.isValid()) {
        picture_ = {};
        repaint(screen_);
    }
}

void VideoView::paint(::juce::Graphics& g)
{
    g.setColour(theme::surfaceRaised.withAlpha(0.5F));
    g.fillRoundedRectangle(getLocalBounds().toFloat(), theme::radiusPanel);
    g.setColour(screenColour);
    g.fillRect(screen_);
    if (!showsPicture()) {
        return;
    }
    const auto placement = ::juce::RectanglePlacement{::juce::RectanglePlacement::centred};
    g.drawImage(picture_, screen_.toFloat(), placement);
    if (overlay_.isNotEmpty()) {
        const auto font = ::juce::Font{theme::bodyFont()};
        const int width = ::juce::GlyphArrangement::getStringWidthInt(font, overlay_) + (2 * theme::space2);
        const auto box = screen_.reduced(theme::space2).removeFromBottom(overlayHeight).removeFromLeft(width);
        g.setColour(overlayBackground);
        g.fillRoundedRectangle(box.toFloat(), theme::radiusControl);
        g.setColour(overlaySlow_ ? theme::warning : theme::textPrimary);
        g.setFont(font);
        g.drawText(overlay_, box.reduced(theme::space2, 0), ::juce::Justification::centredLeft, true);
    }
}

void VideoView::paintOverChildren(::juce::Graphics& g)
{
    if (!countdown_) {
        return;
    }
    g.setColour(countdownShade);
    g.fillRect(screen_);
    g.setColour(theme::textPrimary);
    g.setFont(::juce::Font{theme::countdownFont()});
    g.drawText(::juce::String{*countdown_}, screen_, ::juce::Justification::centred, false);
}

void VideoView::resized()
{
    auto area = getLocalBounds();
    auto toolbar =
        area.removeFromBottom(theme::controlHeight + (2 * theme::space2)).reduced(theme::space4, theme::space2);
    choose_.setBounds(toolbar.removeFromRight(theme::buttonWidth));
    toolbar.removeFromRight(theme::space2);
    turnOff_.setBounds(toolbar.removeFromRight(theme::buttonWidth));
    toolbar.removeFromRight(theme::space2);
    heading_.setBounds(toolbar.removeFromLeft(80));
    details_.setBounds(toolbar);
    screen_ = area;

    // A banner can leave a low screen: the text gives way, so heading and button stay inside it.
    const int fixedHeight = lineHeight + theme::space2 + theme::controlHeight;
    const int textHeight = std::clamp(screen_.getHeight() - fixedHeight, 0, lineHeight * 3);
    auto beside = screen_;
    if (phoneCode_.isVisible()) {
        const int side = std::min(screen_.getHeight() - (2 * theme::space2), largestCode);
        auto both = screen_.withSizeKeepingCentre(std::min(side + theme::space6 + messageWidth, screen_.getWidth()),
            std::max(side, fixedHeight + textHeight));
        phoneCode_.setBounds(both.removeFromLeft(side).withSizeKeepingCentre(side, side));
        beside = both.withTrimmedLeft(theme::space6);
    }
    auto message = beside.withSizeKeepingCentre(std::min(messageWidth, beside.getWidth()), fixedHeight + textHeight);
    messageHeading_.setBounds(message.removeFromTop(lineHeight));
    message_.setBounds(message.removeFromTop(textHeight));
    message.removeFromTop(theme::space2);
    retry_.setBounds(
        message.removeFromTop(theme::controlHeight).withSizeKeepingCentre(theme::buttonWidth, theme::controlHeight));
    reportViewSize();
}

void VideoView::reportViewSize()
{
    const auto physical = (screen_.toFloat() * ::juce::Component::getApproximateScaleFactorForComponent(this))
                              .getSmallestIntegerContainer();
    preview_.setViewSize(static_cast<std::uint32_t>(std::max(0, physical.getWidth())),
        static_cast<std::uint32_t>(std::max(0, physical.getHeight())));
}

void VideoView::refreshPicture()
{
    if (!running_ || !preview_.take(frame_) || frame_.width == 0 || frame_.height == 0) {
        return;
    }
    const auto width = static_cast<int>(frame_.width);
    const auto height = static_cast<int>(frame_.height);
    if (!picture_.isValid() || picture_.getWidth() != width || picture_.getHeight() != height) {
        picture_ = ::juce::Image{::juce::Image::ARGB, width, height, false};
    }
    // The preview is B, G, R, A bytes with opaque alpha: JUCE's ARGB layout on little-endian desktops.
    const ::juce::Image::BitmapData pixels{picture_, ::juce::Image::BitmapData::writeOnly};
    const auto rowBytes = static_cast<std::size_t>(width) * 4;
    const std::span source{frame_.pixels};
    for (int row = 0; row < height; ++row) {
        const auto line = source.subspan(static_cast<std::size_t>(row) * rowBytes, rowBytes);
        std::memcpy(pixels.getLinePointer(row), line.data(), line.size());
    }
    repaint(screen_);
}

void VideoView::timerCallback()
{
    refreshPicture();
}

::juce::String VideoView::messageText() const
{
    return messageHeading_.isVisible() ? messageHeading_.getText() + ". " + message_.getText() : ::juce::String{};
}

} // namespace gc::adapters
