// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/CameraText.h"

#include <cmath>

namespace gc::adapters {

namespace {

/// Below this share of the nominal rate the preview says the camera is slow.
constexpr double slowShare = 0.85;
/// How long advice must hold before it is shown, and how long it is shown.
constexpr double adviceWaitSeconds = 3.0;
constexpr double adviceShowSeconds = 10.0;

::juce::String toJuce(const std::string& text)
{
    return ::juce::String::fromUTF8(text.c_str());
}

::juce::String formatName(const video::CameraMode& mode)
{
    switch (mode.format) {
    case video::PixelFormat::Mjpeg: return "MJPEG";
    case video::PixelFormat::Yuyv422: return "YUYV";
    case video::PixelFormat::Nv12: return "NV12";
    case video::PixelFormat::H264: return "H.264";
    case video::PixelFormat::Other: break;
    }
    return toJuce(mode.formatName).trim();
}

} // namespace

::juce::String describeFps(double fps)
{
    const double rounded = std::round(fps * 100.0) / 100.0;
    if (std::abs(rounded - std::round(rounded)) < 0.005) {
        return ::juce::String{static_cast<int>(std::lround(rounded))};
    }
    return ::juce::String{rounded, std::abs((rounded * 10.0) - std::round(rounded * 10.0)) < 0.05 ? 1 : 2};
}

::juce::String describeSize(const video::CameraMode& mode)
{
    return ::juce::String{static_cast<int>(mode.width)} + utf8(timesSign) +
        ::juce::String{static_cast<int>(mode.height)};
}

::juce::String describeMode(const video::CameraMode& mode)
{
    return describeSize(mode) + utf8(middleDot) + describeFps(mode.fps.perSecond()) + " fps" + utf8(middleDot) +
        formatName(mode);
}

CameraMessage describeCamera(const application::CameraState& camera)
{
    using application::CameraStatus;
    const auto name = toJuce(camera.deviceName);
    switch (camera.status) {
    case CameraStatus::Off:
        return {.heading = TRANS("No camera"),
            .message = TRANS("Choose a camera to see yourself here."),
            .offerRetry = false};
    case CameraStatus::Opening:
        return {.heading = TRANS("Starting the camera..."), .message = name, .offerRetry = false};
    case CameraStatus::Running: return {};
    case CameraStatus::NotFound:
        return {.heading = TRANS("Camera not connected"),
            .message = TRANS("Connect \"%s\" and press Retry, or choose another camera.").replace("%s", name),
            .offerRetry = true};
    case CameraStatus::Busy:
        return {.heading = TRANS("The camera could not start"),
            .message =
                TRANS("Try another mode or press Retry. If it still fails, close other programs that may use the "
                      "camera and check the system's privacy settings for it."),
            .offerRetry = true};
    case CameraStatus::Blocked:
        return {.heading = TRANS("Camera access is blocked"),
            .message =
                TRANS("Allow camera access for desktop apps in the system's privacy settings, then press Retry."),
            .offerRetry = true};
    case CameraStatus::Unsupported:
        return {.heading = TRANS("This mode is not available"),
            .message = TRANS("\"%s\" does not offer the chosen mode any more. Choose another one.").replace("%s", name),
            .offerRetry = false};
    case CameraStatus::Lost:
        return {.heading = TRANS("Camera disconnected"),
            .message = TRANS("\"%s\" stopped sending video. Check the cable and press Retry.").replace("%s", name),
            .offerRetry = true};
    case CameraStatus::WaitingForPhone:
        return {.heading = TRANS("Scan this code with your phone"),
            .message = camera.phone && camera.phone->waitingLong
                ? TRANS("No phone yet. Check that it is in the same Wi-Fi as this PC, and that the PC's firewall lets "
                        "GuitarCam through, also in public networks.")
                : TRANS(
                      "Open its camera app and point it here, in the same Wi-Fi as this PC. The browser may warn that "
                      "it does not know the page: your own PC makes it, so go on."),
            .offerRetry = false};
    case CameraStatus::NoNetwork:
        return {.heading = TRANS("This PC is in no network"),
            .message = TRANS("Connect it to the same Wi-Fi or router as your phone and press Retry."),
            .offerRetry = true};
    case CameraStatus::PhonePageFailed:
        return {.heading = TRANS("The page for your phone could not be opened"),
            .message = TRANS("Press Retry or choose another camera. The log says what happened: Settings opens it."),
            .offerRetry = true};
    }
    return {};
}

CameraOverlay describeOverlay(const application::CameraState& camera)
{
    if (camera.status != application::CameraStatus::Running || !camera.mode) {
        return {};
    }
    // Only advice, never numbers: frame rates are not shown, to keep the screen simple.
    const bool slow = camera.measuredFps > 0.0 && camera.measuredFps < camera.mode->fps.perSecond() * slowShare;
    ::juce::StringArray advice;
    if (slow) {
        advice.add(TRANS("More light helps the camera film smoothly"));
    }
    if (camera.phone && !camera.phone->compressesVideo) {
        advice.add(TRANS("This phone's browser sends lower quality"));
    }
    return {.text = advice.joinIntoString(utf8(emDash)), .slow = slow};
}

CameraOverlay CameraAdvice::next(const application::CameraState& camera, double nowSeconds)
{
    if (camera.status != application::CameraStatus::Running) {
        *this = {};
        return {};
    }
    if (told_) {
        return shownFrom_ && nowSeconds - *shownFrom_ < adviceShowSeconds ? shown_ : CameraOverlay{};
    }
    auto advice = describeOverlay(camera);
    if (advice.text.isEmpty()) {
        since_.reset();
        return {};
    }
    if (!since_) {
        since_ = nowSeconds;
    }
    if (nowSeconds - *since_ < adviceWaitSeconds) {
        return {};
    }
    told_ = true;
    shownFrom_ = nowSeconds;
    shown_ = advice;
    return advice;
}

} // namespace gc::adapters
