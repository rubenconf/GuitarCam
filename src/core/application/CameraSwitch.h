// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/ports/CameraStream.h"

#include <string>
#include <utility>

namespace gc::application {

/// The connected cameras and the phone as one: each id opens where it belongs. Like any stream, for the capture thread.
class CameraSwitch final : public video::CameraStream {
public:
    CameraSwitch(video::CameraStream& cameras, video::CameraStream& phone, std::string phoneId)
        : cameras_(cameras)
        , phone_(phone)
        , phoneId_(std::move(phoneId))
    {}

    Expected<void> open(const std::string& deviceId, const video::CameraMode& mode) override
    {
        open_ = deviceId == phoneId_ ? &phone_ : &cameras_;
        return open_->open(deviceId, mode);
    }
    Expected<void> read(video::CameraPacket& packet) override { return open_->read(packet); }
    void close() override { open_->close(); }
    void interrupt() noexcept override
    {
        cameras_.interrupt();
        phone_.interrupt();
    }

private:
    video::CameraStream& cameras_;
    video::CameraStream& phone_;
    std::string phoneId_;
    video::CameraStream* open_{&cameras_};
};

} // namespace gc::application
