// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/ports/CameraCatalog.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gc::test {

/// A `CameraCatalog` that lists what the test sets; `setFailure` makes `list` fail.
class FakeCameraCatalog final : public video::CameraCatalog {
public:
    [[nodiscard]] Expected<std::vector<video::CameraDevice>> list() override
    {
        ++lists_;
        if (failure_) {
            return std::unexpected(*failure_);
        }
        return devices_;
    }

    void setDevices(std::vector<video::CameraDevice> devices) { devices_ = std::move(devices); }
    void setFailure(std::optional<Error> failure) { failure_ = std::move(failure); }
    [[nodiscard]] int lists() const { return lists_; }

private:
    std::vector<video::CameraDevice> devices_;
    std::optional<Error> failure_;
    int lists_{0};
};

/// The dev webcam's modes (MJPEG and YUYV at three sizes), as V4L2 lists them.
inline video::CameraDevice testCamera(std::string id = "/dev/video0", std::string name = "Test Camera")
{
    const auto mode = [](std::uint32_t width, std::uint32_t height, std::uint32_t fps, video::PixelFormat format,
                          const char* formatName) {
        return video::CameraMode{.width = width,
            .height = height,
            .fps = {.numerator = fps, .denominator = 1},
            .format = format,
            .formatName = formatName};
    };
    using video::PixelFormat;
    return {.id = std::move(id),
        .name = std::move(name),
        .modes = {mode(1280, 720, 30, PixelFormat::Mjpeg, "MJPG"), mode(640, 480, 30, PixelFormat::Mjpeg, "MJPG"),
            mode(640, 360, 30, PixelFormat::Mjpeg, "MJPG"), mode(1280, 720, 10, PixelFormat::Yuyv422, "YUYV"),
            mode(640, 480, 30, PixelFormat::Yuyv422, "YUYV"), mode(640, 360, 30, PixelFormat::Yuyv422, "YUYV")}};
}

} // namespace gc::test
