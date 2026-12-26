// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/CameraController.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>

namespace gc::application {

namespace {

/// How long the recorder may fall behind (a busy disk) before frames are dropped. Raw ones are large (4 MB at 1080p),
/// so fewer are held.
constexpr double compressedVideoBufferSeconds = 2.0;
constexpr double rawVideoBufferSeconds = 0.5;
constexpr std::size_t minimumVideoBuffer = 8;

constexpr auto phoneName = "Phone (Wi-Fi)";
/// Refreshes (30 Hz) without a phone before saying what may be in the way: 30 s.
constexpr int phoneWaitIsLong = 900;

/// The phone as one more camera. There is nothing to choose: it films as well as it can, up to this, and says how.
video::CameraDevice phoneDevice()
{
    const video::CameraMode best{.width = 3840,
        .height = 2160,
        .fps = {.numerator = 60, .denominator = 1},
        .format = video::PixelFormat::H264,
        .formatName = "H.264"};
    return {.id = phoneCameraId, .name = phoneName, .modes = {best}};
}

std::vector<video::CameraMode> modesOf(const video::CameraDevice& device)
{
    return device.id == phoneCameraId ? device.modes : video::pickerModes(device);
}

std::string describe(const video::CameraMode& mode)
{
    return std::format("{}x{} {:.4g} fps {}", mode.width, mode.height, mode.fps.perSecond(), mode.formatName);
}

session::CameraSetting toSetting(const video::CameraDevice& device, const video::CameraMode& mode)
{
    return {.id = device.id,
        .name = device.name,
        .width = mode.width,
        .height = mode.height,
        .fpsNumerator = mode.fps.numerator,
        .fpsDenominator = mode.fps.denominator,
        .format = toText(mode.format)};
}

bool matches(const video::CameraMode& mode, const session::CameraSetting& saved)
{
    return mode.width == saved.width && mode.height == saved.height &&
        mode.fps == video::FrameRate{.numerator = saved.fpsNumerator, .denominator = saved.fpsDenominator} &&
        toText(mode.format) == saved.format;
}

/// The status a camera that could not be opened is shown with.
CameraStatus openFailure(ErrorCode code)
{
    switch (code) {
    case ErrorCode::NotFound: return CameraStatus::NotFound;
    case ErrorCode::PermissionDenied: return CameraStatus::Blocked;
    case ErrorCode::InvalidArgument:
    case ErrorCode::Unimplemented: return CameraStatus::Unsupported;
    default: return CameraStatus::Busy;
    }
}

} // namespace

std::string toText(video::PixelFormat format)
{
    switch (format) {
    case video::PixelFormat::Mjpeg: return "mjpeg";
    case video::PixelFormat::Yuyv422: return "yuyv422";
    case video::PixelFormat::Nv12: return "nv12";
    case video::PixelFormat::H264: return "h264";
    case video::PixelFormat::Other: break;
    }
    return {};
}

CameraController::CameraController(video::CameraCatalog& catalog, video::CameraStream& stream,
    video::PhoneServer& phoneServer, video::PreviewDecoder& decoder, video::FrameBuffer& preview,
    StoredDocument<session::Settings>& settings, Log& log)
    : preview_(preview)
    , settings_(settings)
    , log_(log)
    , catalog_(catalog)
    , phoneServer_(phoneServer)
    , streams_(stream, phone_, phoneCameraId)
    , capture_(streams_)
    , previewThread_(capture_, decoder, preview)
{}

CameraController::~CameraController()
{
    stopCapture();
}

void CameraController::start()
{
    list();
    open();
}

void CameraController::list()
{
    auto listed = catalog_.list();
    if (!listed) {
        log_.warn("Could not list the cameras ({})", listed.error().message);
        listed = std::vector<video::CameraDevice>{};
    }
    devices_ = std::move(*listed);
    devices_.push_back(phoneDevice());
    state_.devices.clear();
    for (const auto& device : devices_) {
        state_.devices.push_back({.id = device.id, .name = device.name});
    }
}

const video::CameraDevice* CameraController::findSaved(const session::CameraSetting& saved) const
{
    const auto byId = std::ranges::find(devices_, saved.id, &video::CameraDevice::id);
    if (byId != devices_.end()) {
        return &*byId;
    }
    // Windows may give a camera a new id on another USB port: a single camera of the same name is that camera.
    if (std::ranges::count(devices_, saved.name, &video::CameraDevice::name) == 1) {
        return &*std::ranges::find(devices_, saved.name, &video::CameraDevice::name);
    }
    return nullptr;
}

void CameraController::open()
{
    stopCapture();
    const auto& saved = settings_.value().camera;
    state_.mode.reset();
    state_.measuredFps = 0.0;
    if (!saved) {
        state_.status = CameraStatus::Off;
        state_.deviceName.clear();
        return;
    }
    state_.deviceName = saved->name;
    const auto* device = findSaved(*saved);
    if (device == nullptr) {
        failed(CameraStatus::NotFound, "not connected");
        return;
    }
    if (device->id != saved->id) {
        log_.info("Camera \"{}\" found under a new id", device->name);
        settings_.update([&](session::Settings& s) { s.camera->id = device->id; });
        settings_.save();
    }
    const auto modes = modesOf(*device);
    const auto mode = std::ranges::find_if(
        modes, [&](const video::CameraMode& m) { return device->id == phoneCameraId || matches(m, *saved); });
    if (mode == modes.end()) {
        failed(CameraStatus::Unsupported, "the saved mode is not offered");
        return;
    }
    state_.mode = *mode;
    if (device->id == phoneCameraId) {
        openPhone();
        return;
    }
    log_.info("Camera: starting \"{}\" in {}", device->name, describe(*mode));
    preview_.clear();
    capture_.start(device->id, *mode);
    followed_ = video::CaptureStatus::Opening;
    state_.status = CameraStatus::Opening;
    if (auto previewing = previewThread_.start(*mode); !previewing) {
        stopCapture();
        failed(CameraStatus::Unsupported, previewing.error().message);
    }
}

void CameraController::openPhone()
{
    log_.info("Camera: waiting for a phone");
    phone_.begin();
    auto address = phoneServer_.start(phone_);
    if (!address) {
        phone_.end();
        failed(address.error().code == ErrorCode::FailedPrecondition ? CameraStatus::NoNetwork
                                                                     : CameraStatus::PhonePageFailed,
            address.error().message);
        return;
    }
    state_.phone = PhoneState{.address = std::move(*address), .waitingLong = false, .name = {}};
    waitForPhone();
}

void CameraController::waitForPhone()
{
    if (!state_.mode) {
        return;
    }
    previewThread_.stop();
    capture_.stop();
    phone_.resume();
    preview_.clear();
    phoneWaitTicks_ = 0;
    state_.measuredFps = 0.0;
    state_.status = CameraStatus::WaitingForPhone;
    followed_ = video::CaptureStatus::Opening;
    auto images = *state_.mode; // the preview is always a series of small images
    images.format = video::PixelFormat::Mjpeg;
    capture_.start(phoneCameraId, images);
    if (auto previewing = previewThread_.start(images); !previewing) {
        stopCapture();
        failed(CameraStatus::Unsupported, previewing.error().message);
    }
}

void CameraController::followPhone()
{
    if (!state_.phone || !state_.mode) {
        return;
    }
    auto& shown = *state_.phone;
    auto& mode = *state_.mode;
    const auto phone = phone_.status();
    const auto status = capture_.status();
    if (status == video::CaptureStatus::Running) {
        if (followed_ != status) {
            log_.info("Camera: {} connected", phone.phone.name);
        }
        state_.status = CameraStatus::Running;
        state_.measuredFps = phone.report.fps;
        shown.name = phone.phone.name;
        shown.compressesVideo = phone.phone.h264;
        const video::CameraMode films{.width = phone.phone.width,
            .height = phone.phone.height,
            .fps = {.numerator = phone.phone.fps, .denominator = 1},
            .format = phone.phone.h264 ? video::PixelFormat::H264 : video::PixelFormat::Mjpeg,
            .formatName = phone.phone.h264 ? "H.264" : "JPEG"};
        if (mode != films) {
            log_.info("Camera: the phone films {} ({})", describe(films), phone.phone.camera);
            mode = films;
        }
        followed_ = status;
    } else if (status == video::CaptureStatus::Lost || status == video::CaptureStatus::OpenFailed) {
        log_.warn("Camera: the phone went away");
        shown.name.clear();
        waitForPhone();
        return;
    } else {
        phoneWaitTicks_ = std::min(phoneWaitTicks_ + 1, phoneWaitIsLong);
    }
    shown.waitingLong = phoneWaitTicks_ == phoneWaitIsLong;
}

void CameraController::startRecording(VideoTap& tap)
{
    if (state_.phone) {
        phone_.startRecording(tap, video::VideoCapture::steadyNanoseconds());
    } else {
        capture_.startRecording(tap);
    }
}

void CameraController::stopRecording()
{
    capture_.stopRecording();
    phone_.stopRecording(video::VideoCapture::steadyNanoseconds());
}

void CameraController::releaseRecording()
{
    capture_.stopRecording();
    phone_.release();
}

std::size_t CameraController::tapFrames() const
{
    if (state_.phone) {
        return video::PhoneSession::tapFrames;
    }
    const auto& mode = *state_.mode;
    const double seconds = mode.compressed() ? compressedVideoBufferSeconds : rawVideoBufferSeconds;
    return std::max(minimumVideoBuffer, static_cast<std::size_t>(mode.fps.perSecond() * seconds));
}

void CameraController::stopCapture()
{
    previewThread_.stop();
    capture_.stop();
    if (state_.phone) {
        phone_.end();
        phoneServer_.stop();
        state_.phone.reset();
    }
    followed_ = video::CaptureStatus::Stopped;
}

void CameraController::failed(CameraStatus status, const std::string& why)
{
    state_.status = status;
    state_.measuredFps = 0.0;
    log_.warn("Camera \"{}\": {}", state_.deviceName, why);
}

void CameraController::openPicker()
{
    list();
    const auto& saved = settings_.value().camera;
    const auto* current = saved ? findSaved(*saved) : nullptr;
    if (current == nullptr && !devices_.empty()) {
        current = &devices_.front();
    }
    state_.picker = {.open = true, .deviceId = {}, .modes = {}};
    if (current != nullptr) {
        selectCamera(current->id);
    }
}

void CameraController::selectCamera(const std::string& id)
{
    const auto device = std::ranges::find(devices_, id, &video::CameraDevice::id);
    if (!state_.picker.open || device == devices_.end()) {
        return;
    }
    state_.picker.deviceId = device->id;
    state_.picker.modes = modesOf(*device);
}

void CameraController::chooseMode(const video::CameraMode& mode)
{
    const auto device = std::ranges::find(devices_, state_.picker.deviceId, &video::CameraDevice::id);
    if (!state_.picker.open || device == devices_.end() || !std::ranges::contains(state_.picker.modes, mode)) {
        return;
    }
    state_.picker = {};
    settings_.update([&](session::Settings& s) { s.camera = toSetting(*device, mode); });
    settings_.save();
    open();
}

void CameraController::cancelPicker()
{
    state_.picker = {};
}

void CameraController::retry()
{
    list();
    open();
}

void CameraController::turnOff()
{
    stopCapture();
    preview_.clear();
    settings_.update([](session::Settings& s) { s.camera.reset(); });
    settings_.save();
    log_.info("Camera turned off");
    open();
}

void CameraController::poll()
{
    if (state_.phone) {
        followPhone();
        return;
    }
    const auto status = capture_.status();
    if (status == video::CaptureStatus::Running) {
        state_.status = CameraStatus::Running;
        state_.measuredFps = capture_.stats().measuredFps;
    }
    if (status == followed_) {
        return;
    }
    followed_ = status;
    const auto error = capture_.error();
    const auto why = error ? error->message : std::string{};
    if (status == video::CaptureStatus::Running) {
        log_.info("Camera \"{}\" running", state_.deviceName);
    } else if (status == video::CaptureStatus::OpenFailed) {
        previewThread_.stop();
        failed(openFailure(error ? error->code : ErrorCode::Unavailable), why);
    } else if (status == video::CaptureStatus::Lost) {
        previewThread_.stop();
        failed(CameraStatus::Lost, why);
    }
}

} // namespace gc::application
