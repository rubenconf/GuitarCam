// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"
#include "core/video/Camera.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <optional>

namespace gc::adapters {

/// UI text with characters outside ASCII, written as UTF-8 escapes: JUCE reads plain `const char*` literals as ASCII.
[[nodiscard]] inline ::juce::String utf8(const char* text)
{
    return ::juce::String::fromUTF8(text);
}
inline constexpr const char* timesSign = " \xc3\x97 ";  ///< " × "
inline constexpr const char* middleDot = " \xc2\xb7 ";  ///< " · "
inline constexpr const char* emDash = " \xe2\x80\x94 "; ///< " — "

/// A mode as the picker lists it: "1280 × 720 · 30 fps · MJPEG".
[[nodiscard]] ::juce::String describeMode(const video::CameraMode& mode);
/// The size of the picture, as the camera bar shows it: "1280 × 720". Frame rates are not shown (simpler).
[[nodiscard]] ::juce::String describeSize(const video::CameraMode& mode);
/// A frame rate with the decimals it needs: "30", "29.97", "7.5".
[[nodiscard]] ::juce::String describeFps(double fps);

/// What the video area says instead of the picture, and which buttons it offers.
struct CameraMessage {
    ::juce::String heading; ///< empty while the picture is shown
    ::juce::String message;
    bool offerRetry{false};
};
[[nodiscard]] CameraMessage describeCamera(const application::CameraState& camera);

/// Advice over the running preview, never numbers: a hint when the camera is slower than its mode (webcams lower their
/// frame rate in dim light) or when the phone sends lower quality.
struct CameraOverlay {
    ::juce::String text;
    bool slow{false};
};
[[nodiscard]] CameraOverlay describeOverlay(const application::CameraState& camera);

/// The advice, told once and calmly: only after it has held for a few seconds, then for a few seconds, and not again
/// until another camera starts. A camera hovering around the limit does not make it blink. Message thread only.
class CameraAdvice {
public:
    [[nodiscard]] CameraOverlay next(const application::CameraState& camera, double nowSeconds);

private:
    std::optional<double> since_;     ///< when the present advice began to hold
    std::optional<double> shownFrom_; ///< when it was shown
    CameraOverlay shown_;
    bool told_{false};
};

} // namespace gc::adapters
