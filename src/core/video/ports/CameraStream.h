// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/video/Camera.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace gc::video {

/// One frame as the camera sent it (MJPEG image or raw frame).
struct CameraPacket {
    std::vector<std::byte> data;  ///< reused between reads: its capacity grows to the largest frame and stays
    std::int64_t deviceTimeUs{0}; ///< the driver's timestamp (microseconds; its origin is the driver's)
};

/// Driven port: one open camera. Every call except `interrupt` is made on the capture thread.
class CameraStream {
public:
    CameraStream() = default;
    CameraStream(const CameraStream&) = delete;
    CameraStream& operator=(const CameraStream&) = delete;
    CameraStream(CameraStream&&) = delete;
    CameraStream& operator=(CameraStream&&) = delete;
    virtual ~CameraStream() = default;

    /// Opens `deviceId` (from `CameraCatalog`) in exactly `mode`. NotFound (unplugged), Unavailable (in use by another
    /// program), PermissionDenied (blocked by the system's privacy settings), InvalidArgument (mode refused).
    virtual Expected<void> open(const std::string& deviceId, const CameraMode& mode) = 0;
    /// Waits for the next frame and stores it in `packet`. DeadlineExceeded when none came within about a second,
    /// Cancelled after `interrupt`, Unavailable when the camera stopped delivering (unplugged).
    virtual Expected<void> read(CameraPacket& packet) = 0;
    virtual void close() = 0;
    /// Any thread: makes a waiting `open` or `read` return Cancelled soon.
    virtual void interrupt() noexcept = 0;
};

} // namespace gc::video
