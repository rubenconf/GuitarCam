// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <compare>
#include <cstdint>
#include <string>
#include <vector>

namespace gc::video {

/// How the camera delivers its frames.
enum class PixelFormat : std::uint8_t {
    Mjpeg,   ///< compressed: recorded untouched
    Yuyv422, ///< raw
    Nv12,    ///< raw
    H264,    ///< compressed: hidden from the picker
    Other,   ///< raw format GuitarCam does not name; `CameraMode::formatName` says which
};

/// A frame rate as an exact fraction (e.g. 30000/1001), as the camera reports it.
struct FrameRate {
    std::uint32_t numerator{0};
    std::uint32_t denominator{1};

    /// The same rate in lowest terms (0/1 for an invalid rate).
    [[nodiscard]] FrameRate reduced() const noexcept;
    [[nodiscard]] double perSecond() const noexcept;
    /// Equal rates compare equal whatever their terms (30/1 == 60/2).
    [[nodiscard]] bool operator==(const FrameRate& other) const noexcept;
    [[nodiscard]] std::partial_ordering operator<=>(const FrameRate& other) const noexcept;
};

/// One way a camera can deliver video: size × frame rate × pixel format (the user picks one).
struct CameraMode {
    std::uint32_t width{0};
    std::uint32_t height{0};
    FrameRate fps;
    PixelFormat format{PixelFormat::Other};
    std::string formatName; ///< the driver's name for the format (e.g. "MJPG", "YUYV"), for display and logs

    [[nodiscard]] bool compressed() const noexcept;
    bool operator==(const CameraMode&) const = default;
};

/// A camera and every mode it offers.
struct CameraDevice {
    std::string id;   ///< what the capture adapter opens (stable while the camera stays plugged into the same port)
    std::string name; ///< shown to the user
    std::vector<CameraMode> modes;

    bool operator==(const CameraDevice&) const = default;
};

/// The modes the mode picker offers: only formats GuitarCam can show and record (MJPEG, YUYV, NV12;
/// no H.264), no duplicates, largest size first, then highest frame rate, then MJPEG before raw formats.
[[nodiscard]] std::vector<CameraMode> pickerModes(const CameraDevice& device);

} // namespace gc::video
