// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/video/Camera.h"

#include <algorithm>
#include <numeric>
#include <tuple>

namespace gc::video {

FrameRate FrameRate::reduced() const noexcept
{
    if (numerator == 0 || denominator == 0) {
        return {.numerator = 0, .denominator = 1};
    }
    const auto divisor = std::gcd(numerator, denominator);
    return {.numerator = numerator / divisor, .denominator = denominator / divisor};
}

double FrameRate::perSecond() const noexcept
{
    return denominator == 0 ? 0.0 : static_cast<double>(numerator) / static_cast<double>(denominator);
}

bool FrameRate::operator==(const FrameRate& other) const noexcept
{
    const auto a = reduced();
    const auto b = other.reduced();
    return a.numerator == b.numerator && a.denominator == b.denominator;
}

std::partial_ordering FrameRate::operator<=>(const FrameRate& other) const noexcept
{
    // Cross-multiplied in 64 bits: exact for 32-bit terms.
    const auto left = static_cast<std::uint64_t>(numerator) * other.denominator;
    const auto right = static_cast<std::uint64_t>(other.numerator) * denominator;
    return left <=> right;
}

bool CameraMode::compressed() const noexcept
{
    return format == PixelFormat::Mjpeg || format == PixelFormat::H264;
}

std::vector<CameraMode> pickerModes(const CameraDevice& device)
{
    std::vector<CameraMode> modes;
    for (const auto& mode : device.modes) {
        const bool usable = mode.format == PixelFormat::Mjpeg || mode.format == PixelFormat::Yuyv422 ||
            mode.format == PixelFormat::Nv12;
        if (usable && mode.width > 0 && mode.height > 0 && mode.fps.perSecond() > 0.0 &&
            !std::ranges::contains(modes, mode)) {
            modes.push_back(mode);
        }
    }
    const auto order = [](const CameraMode& mode) {
        const auto pixels = static_cast<std::uint64_t>(mode.width) * mode.height;
        return std::tuple{pixels, mode.width, mode.fps.perSecond(), mode.format == PixelFormat::Mjpeg};
    };
    std::ranges::stable_sort(modes, std::greater{}, order);
    return modes;
}

} // namespace gc::video
