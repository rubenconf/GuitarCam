// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"
#include "core/application/CameraSwitch.h"
#include "core/application/StoredDocument.h"
#include "core/base/Log.h"
#include "core/base/VideoTap.h"
#include "core/session/Settings.h"
#include "core/video/CameraPreview.h"
#include "core/video/FrameBuffer.h"
#include "core/video/PhoneSession.h"
#include "core/video/VideoCapture.h"
#include "core/video/ports/CameraCatalog.h"
#include "core/video/ports/CameraStream.h"
#include "core/video/ports/PhoneServer.h"
#include "core/video/ports/PreviewDecoder.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace gc::application {

/// Keeps the chosen camera running: opens the saved camera and mode at start, runs the mode picker, remembers
/// every choice and turns failures into a `CameraState` the UI explains. Main thread only.
class CameraController final {
public:
    CameraController(video::CameraCatalog& catalog, video::CameraStream& stream, video::PhoneServer& phoneServer,
        video::PreviewDecoder& decoder, video::FrameBuffer& preview, StoredDocument<session::Settings>& settings,
        Log& log);
    CameraController(const CameraController&) = delete;
    CameraController& operator=(const CameraController&) = delete;
    CameraController(CameraController&&) = delete;
    CameraController& operator=(CameraController&&) = delete;
    ~CameraController();

    /// Lists the cameras and opens the saved one, if any.
    void start();
    void openPicker();
    void selectCamera(const std::string& id);
    void chooseMode(const video::CameraMode& mode);
    void cancelPicker();
    void retry();
    void turnOff();
    /// Follows the capture (30 Hz refresh): status changes and measured frame rate.
    void poll();

    [[nodiscard]] const CameraState& state() const noexcept { return state_; }

    /// While a take records, the running camera's frames also go to `tap`.
    void startRecording(VideoTap& tap);
    /// The take is over. A phone may still owe some of its video: the tap is in use until `releaseRecording`.
    void stopRecording();
    [[nodiscard]] bool receiving() const { return phone_.receiving(); }
    /// The phone went away before the end of the take.
    [[nodiscard]] bool endMissing() const { return phone_.endMissing(); }
    /// How much video the phone says it has not sent.
    [[nodiscard]] double secondsToReceive() const { return phone_.status().report.waitingSeconds; }
    /// No frame goes to the tap once this returns.
    void releaseRecording();
    /// How many frames the tap of a take must hold.
    [[nodiscard]] std::size_t tapFrames() const;

private:
    /// Refreshes the list of connected cameras.
    void list();
    /// Starts the camera and mode saved in the settings.
    void open();
    void stopCapture();
    void openPhone();
    /// Waits for a phone to open the page and shows what it sends.
    void waitForPhone();
    void followPhone();
    [[nodiscard]] const video::CameraDevice* findSaved(const session::CameraSetting& saved) const;
    void failed(CameraStatus status, const std::string& why);

    video::FrameBuffer& preview_;
    StoredDocument<session::Settings>& settings_;
    Log& log_;
    video::CameraCatalog& catalog_;
    video::PhoneServer& phoneServer_;
    video::PhoneSession phone_{video::VideoCapture::steadyNanoseconds};
    CameraSwitch streams_;
    video::VideoCapture capture_;
    video::CameraPreview previewThread_; // declared after capture_: stopped before it
    std::vector<video::CameraDevice> devices_;
    CameraState state_;
    video::CaptureStatus followed_{video::CaptureStatus::Stopped};
    int phoneWaitTicks_{0};
};

/// How a pixel format is written in the settings ("mjpeg", "yuyv422", "nv12"; empty for formats never saved).
[[nodiscard]] std::string toText(video::PixelFormat format);

} // namespace gc::application
