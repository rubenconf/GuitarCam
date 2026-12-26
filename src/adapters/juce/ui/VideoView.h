// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "adapters/juce/ui/CameraText.h"
#include "adapters/juce/ui/QrCodeView.h"
#include "core/application/AppState.h"
#include "core/application/ports/AppActions.h"
#include "core/video/FrameBuffer.h"
#include "core/video/PreviewFrame.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

namespace gc::adapters {

/// The camera panel: the live preview fitted to the panel with its aspect ratio, advice over it when it helps,
/// the countdown before a take, and, when there is no picture, what is wrong and what to do (Choose camera..., Retry,
/// Turn off). While it waits for a phone, the code to scan is beside
/// the text.
class VideoView final : public ::juce::Component, private ::juce::Timer {
public:
    VideoView(application::AppActions& actions, video::FrameBuffer& preview);
    ~VideoView() override;
    VideoView(const VideoView&) = delete;
    VideoView& operator=(const VideoView&) = delete;
    VideoView(VideoView&&) = delete;
    VideoView& operator=(VideoView&&) = delete;

    void show(const application::AppState& state);

    void paint(::juce::Graphics& g) override;
    void paintOverChildren(::juce::Graphics& g) override;
    void resized() override;

    /// Takes the newest preview frame now (the 30 Hz timer does it otherwise); for tests.
    void refreshPicture();
    /// What the panel says instead of the picture (empty while it shows the picture), for tests and screen readers.
    [[nodiscard]] ::juce::String messageText() const;
    [[nodiscard]] ::juce::String overlayText() const { return overlay_; }
    [[nodiscard]] bool showsPicture() const noexcept { return running_ && picture_.isValid(); }

private:
    void timerCallback() override;
    void reportViewSize();

    application::AppActions& actions_;
    video::FrameBuffer& preview_;
    video::PreviewFrame frame_;
    ::juce::Image picture_;
    ::juce::Label heading_;
    ::juce::Label details_;
    ::juce::TextButton choose_;
    ::juce::TextButton turnOff_;
    ::juce::Label messageHeading_;
    ::juce::Label message_;
    ::juce::TextButton retry_;
    QrCodeView phoneCode_;
    ::juce::Rectangle<int> screen_;
    ::juce::String overlay_;
    ::juce::String announced_;
    std::optional<int> countdown_; ///< seconds until the take starts
    bool overlaySlow_{false};
    CameraAdvice advice_;
    bool running_{false};
};

} // namespace gc::adapters
