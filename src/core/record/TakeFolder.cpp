// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/TakeFolder.h"

#include <format>
#include <system_error>

namespace gc::record {

namespace {

/// Bytes per pixel of an MJPEG frame at the camera's quality, on the safe side (webcams: 0.1–0.3).
constexpr double mjpegBytesPerPixel = 0.5;
/// What a phone sends at most: 16 Mbit/s at 1080p and 30 fps, and less per pixel above that.
constexpr double h264BytesPerPixel = 0.04;
constexpr int bytesPerSample = 3; // 24-bit

Error fileError(const std::error_code& error, std::string message, const std::filesystem::path& path)
{
    const ErrorCode code =
        error == std::errc::no_space_on_device ? ErrorCode::ResourceExhausted : ErrorCode::PermissionDenied;
    const auto utf8 = path.u8string();
    return Error{
        .code = code, .message = std::move(message) + ": " + error.message(), .context = {utf8.begin(), utf8.end()}};
}

} // namespace

std::string takeFolderName(std::chrono::local_seconds start)
{
    return std::format("{:%Y-%m-%d_%H-%M-%S}", start);
}

Expected<std::filesystem::path> createTakeFolder(const std::filesystem::path& base, const std::string& name)
{
    std::error_code error;
    std::filesystem::create_directories(base, error);
    if (error) {
        return std::unexpected(fileError(error, "Cannot create the takes folder", base));
    }
    for (int attempt = 1; attempt < 100; ++attempt) {
        auto folder = base / (attempt == 1 ? name : std::format("{}_{}", name, attempt));
        if (std::filesystem::create_directory(folder, error)) {
            return folder;
        }
        if (error) {
            return std::unexpected(fileError(error, "Cannot create the take folder", folder));
        }
    }
    return std::unexpected(
        Error{.code = ErrorCode::AlreadyExists, .message = "Too many takes with this name", .context = name});
}

double takeBytesPerSecond(double sampleRate, int stemChannels, const std::optional<VideoFormat>& video)
{
    double bytes = sampleRate * bytesPerSample * stemChannels;
    if (video && video->fpsDenominator != 0) {
        const double fps = static_cast<double>(video->fpsNumerator) / video->fpsDenominator;
        const double perPixel = video->coding == VideoCoding::H264 ? h264BytesPerPixel : mjpegBytesPerPixel;
        bytes += static_cast<double>(video->width) * video->height * perPixel * fps;
    }
    return bytes;
}

SpaceVerdict judgeSpace(std::uintmax_t availableBytes, double bytesPerSecond)
{
    const double secondsLeft = static_cast<double>(availableBytes) / bytesPerSecond;
    if (secondsLeft < std::chrono::duration<double>{minimumToContinue}.count()) {
        return SpaceVerdict::StopNow;
    }
    if (secondsLeft < std::chrono::duration<double>{minimumToStart}.count()) {
        return SpaceVerdict::TooLittleToStart;
    }
    return SpaceVerdict::Enough;
}

Expected<void> removeIntermediates(const std::filesystem::path& folder)
{
    std::error_code error;
    std::filesystem::remove(folder / take_files::video, error);
    if (error) {
        return std::unexpected(fileError(error, "Cannot remove the intermediate video", folder / take_files::video));
    }
    return {};
}

} // namespace gc::record
