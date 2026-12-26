// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/session/Document.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gc::session {

/// The camera and mode the player chose, in plain values: the session module does not know video types.
struct CameraSetting {
    std::string id;   ///< what the capture opens (`CameraDevice::id`)
    std::string name; ///< shown when the camera is missing, and used to find it again under a new id
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::uint32_t fpsNumerator{0};
    std::uint32_t fpsDenominator{1};
    std::string format; ///< "mjpeg", "yuyv422" or "nv12"

    bool operator==(const CameraSetting&) const = default;
};

/// Where takes go and how they are lined up.
struct RecordingSetting {
    /// Folder of the take folders; empty: the default (`<Videos>/GuitarCam`).
    std::string takesFolder;
    /// Seconds between Record and the start of the take; 0 = none.
    int countdownSeconds{0};
    /// Manual instrument offset `Oi`, milliseconds.
    double instrumentOffsetMs{0.0};
    /// Manual camera offset `C` of each camera (by `CameraSetting::id`), milliseconds.
    std::vector<std::pair<std::string, double>> cameraOffsetsMs;

    /// The camera offset of `cameraId`; 0 when it was never set.
    [[nodiscard]] double cameraOffsetMs(std::string_view cameraId) const;
    void setCameraOffsetMs(std::string_view cameraId, double milliseconds);

    bool operator==(const RecordingSetting&) const = default;
};

/// Machine-level preferences, stored as document "settings".
struct Settings {
    static constexpr std::string_view documentName = "settings";
    /// 2: camera; 3: recording (versions 1 and 2 are still read).
    static constexpr int schemaVersion = 3;

    /// Opaque state of the audio device adapter (driver, device, rate, buffer, channels); empty: system default.
    std::string audioDeviceState;
    /// The first-run hint about turning off the interface's direct monitoring was dismissed.
    bool directMonitorHintDismissed{false};
    /// None until a camera was chosen, and after the player turned the camera off.
    std::optional<CameraSetting> camera;
    RecordingSetting recording;

    bool operator==(const Settings&) const = default;
};

[[nodiscard]] Document toDocument(const Settings& settings);
/// Fails when the document is not a settings document of schema version 1, 2 or 3.
[[nodiscard]] Expected<Settings> settingsFromDocument(const Document& document);

} // namespace gc::session
