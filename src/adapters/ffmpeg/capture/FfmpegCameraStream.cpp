// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/ffmpeg/capture/FfmpegCameraStream.h"

#include "adapters/ffmpeg/capture/DshowFrameRate.h"

// FFmpeg's headers are C without extern "C" guards.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavdevice/avdevice.h>
#include <libavformat/avformat.h>
#include <libavutil/dict.h>
#include <libavutil/error.h>
#include <libavutil/log.h>
}

#include <array>
#include <cerrno>
#include <cstdarg>
#include <cstring>
#include <mutex>
#include <string_view>

namespace gc::adapters {

namespace {

constexpr std::chrono::milliseconds openTimeout{5000};
constexpr std::chrono::milliseconds readTimeout{1000};
constexpr std::string_view filePrefix = "file:";

std::string describe(int error)
{
    std::array<char, AV_ERROR_MAX_STRING_SIZE> text{};
    av_strerror(error, text.data(), text.size());
    return text.data();
}

/// The last error FFmpeg logged on this thread. Its return codes are vague: DirectShow failures are all "I/O error".
thread_local std::string lastLoggedError; // NOLINT(cppcoreguidelines-avoid-non-const-global-variables): C callback

void keepLastError(void* source, int level, const char* format, va_list arguments)
{
    if (level <= AV_LOG_ERROR) {
        std::array<char, 256> line{};
        int withPrefix = 0;
        va_list copy; // NOLINT(cppcoreguidelines-init-variables): va_copy starts it
        va_copy(copy, arguments);
        av_log_format_line2(source, level, format, copy, line.data(), static_cast<int>(line.size()), &withPrefix);
        va_end(copy);
        lastLoggedError = line.data();
        lastLoggedError.erase(lastLoggedError.find_last_not_of(" \n") + 1);
    }
    av_log_default_callback(source, level, format, arguments);
}

/// The system's answer when opening failed, in the port's terms.
Error openError(int error, const std::string& deviceId)
{
    const auto code = [error] {
        if (error == AVERROR(ENOENT) || error == AVERROR(ENODEV) || error == AVERROR(ENXIO)) {
            return ErrorCode::NotFound;
        }
        if (error == AVERROR(EACCES) || error == AVERROR(EPERM)) {
            return ErrorCode::PermissionDenied;
        }
        if (error == AVERROR(EINVAL) || error == AVERROR(ERANGE)) {
            return ErrorCode::InvalidArgument;
        }
        if (error == AVERROR_EXIT) {
            return ErrorCode::Cancelled;
        }
        return ErrorCode::Unavailable; // EBUSY (in use) and anything else the driver says
    }();
    const auto reason = lastLoggedError.empty() ? std::string{} : " (" + lastLoggedError + ")";
    return Error{.code = code, .message = "Cannot open the camera: " + describe(error) + reason, .context = deviceId};
}

/// The input device and the options that ask it for exactly `mode`.
const AVInputFormat* inputFor(
    const std::string& deviceId, const video::CameraMode& mode, AVDictionary** options, AVFormatContext& context)
{
    const auto size = std::to_string(mode.width) + "x" + std::to_string(mode.height);
    const auto rate = std::to_string(mode.fps.numerator) + "/" + std::to_string(mode.fps.denominator);
    av_dict_set(options, "video_size", size.c_str(), 0);
    av_dict_set(options, "framerate", rate.c_str(), 0);
    if (deviceId.starts_with(filePrefix)) { // recorded camera frames (tests): an MJPEG stream or raw frames
        if (mode.format == video::PixelFormat::Mjpeg) {
            av_dict_set(options, "video_size", nullptr, 0);
            return av_find_input_format("mjpeg");
        }
        av_dict_set(options, "pixel_format", mode.format == video::PixelFormat::Nv12 ? "nv12" : "yuyv422", 0);
        return av_find_input_format("rawvideo");
    }
#ifdef _WIN32
    av_dict_set(options, "framerate", dshowFrameRate(mode.fps).c_str(), 0);
    if (mode.format == video::PixelFormat::Mjpeg) {
        context.video_codec_id = AV_CODEC_ID_MJPEG; // what `ffmpeg -vcodec mjpeg -f dshow` sets
    } else if (mode.format == video::PixelFormat::Yuyv422) {
        av_dict_set(options, "pixel_format", "yuyv422", 0);
    } else if (mode.format == video::PixelFormat::Nv12) {
        av_dict_set(options, "pixel_format", "nv12", 0);
    }
    return av_find_input_format("dshow");
#else
    (void)context;
    if (mode.format == video::PixelFormat::Mjpeg) {
        av_dict_set(options, "input_format", "mjpeg", 0);
    } else if (mode.format == video::PixelFormat::Yuyv422) {
        av_dict_set(options, "input_format", "yuyv422", 0);
    } else if (mode.format == video::PixelFormat::Nv12) {
        av_dict_set(options, "input_format", "nv12", 0);
    }
    return av_find_input_format("v4l2");
#endif
}

std::string urlFor(const std::string& deviceId)
{
    if (deviceId.starts_with(filePrefix)) {
        return deviceId.substr(filePrefix.size());
    }
#ifdef _WIN32
    return "video=" + deviceId;
#else
    return deviceId;
#endif
}

} // namespace

FfmpegCameraStream::FfmpegCameraStream()
{
    static std::once_flag registered;
    std::call_once(registered, [] {
        avdevice_register_all();
        av_log_set_callback(&keepLastError);
    });
}

FfmpegCameraStream::~FfmpegCameraStream()
{
    close();
}

int FfmpegCameraStream::interruptCallback(void* self) noexcept
{
    auto& stream = *static_cast<FfmpegCameraStream*>(self);
    if (stream.interrupted_.load(std::memory_order_relaxed)) {
        return 1;
    }
    const auto deadline = stream.deadline_.load(std::memory_order_relaxed);
    if (deadline != 0 && std::chrono::steady_clock::now().time_since_epoch().count() > deadline) {
        stream.timedOut_ = true;
        return 1;
    }
    return 0;
}

Expected<void> FfmpegCameraStream::open(const std::string& deviceId, const video::CameraMode& mode)
{
    close();
    interrupted_.store(false, std::memory_order_relaxed);
    context_ = avformat_alloc_context();
    packet_ = av_packet_alloc();
    if (context_ == nullptr || packet_ == nullptr) {
        close();
        return std::unexpected(Error{.code = ErrorCode::ResourceExhausted, .message = "Out of memory", .context = {}});
    }
    context_->interrupt_callback = AVIOInterruptCB{.callback = &interruptCallback, .opaque = this};

    AVDictionary* options = nullptr;
    const auto* input = inputFor(deviceId, mode, &options, *context_);
    if (input == nullptr) {
        av_dict_free(&options);
        close();
        return std::unexpected(
            Error{.code = ErrorCode::Unimplemented, .message = "This FFmpeg has no camera input", .context = deviceId});
    }
    lastLoggedError.clear();
    timedOut_ = false;
    deadline_.store(
        (std::chrono::steady_clock::now() + openTimeout).time_since_epoch().count(), std::memory_order_relaxed);
    const auto url = urlFor(deviceId);
    int result = avformat_open_input(&context_, url.c_str(), input, &options); // frees the context on failure
    av_dict_free(&options);
    if (result >= 0) {
        result = avformat_find_stream_info(context_, nullptr);
    }
    deadline_.store(0, std::memory_order_relaxed);
    if (result < 0) {
        auto error = timedOut_
            ? Error{.code = ErrorCode::DeadlineExceeded, .message = "The camera did not answer", .context = deviceId}
            : openError(result, deviceId);
        close();
        return std::unexpected(std::move(error));
    }
    streamIndex_ = av_find_best_stream(context_, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (streamIndex_ < 0) {
        close();
        return std::unexpected(
            Error{.code = ErrorCode::InvalidArgument, .message = "No video stream", .context = deviceId});
    }
    return {};
}

Expected<void> FfmpegCameraStream::read(video::CameraPacket& packet)
{
    if (context_ == nullptr) {
        return std::unexpected(
            Error{.code = ErrorCode::FailedPrecondition, .message = "Camera not open", .context = {}});
    }
    for (;;) {
        timedOut_ = false;
        deadline_.store(
            (std::chrono::steady_clock::now() + readTimeout).time_since_epoch().count(), std::memory_order_relaxed);
        const int result = av_read_frame(context_, packet_);
        deadline_.store(0, std::memory_order_relaxed);
        if (result == AVERROR(EAGAIN)) {
            continue;
        }
        if (result < 0) {
            if (interrupted_.load(std::memory_order_relaxed)) {
                return std::unexpected(Error{.code = ErrorCode::Cancelled, .message = "Stopped", .context = {}});
            }
            if (timedOut_) {
                return std::unexpected(
                    Error{.code = ErrorCode::DeadlineExceeded, .message = "No frame for 1 s", .context = {}});
            }
            return std::unexpected(Error{
                .code = ErrorCode::Unavailable, .message = "The camera stopped: " + describe(result), .context = {}});
        }
        if (packet_->stream_index != streamIndex_) {
            av_packet_unref(packet_);
            continue;
        }
        const auto* stream =
            context_->streams[streamIndex_]; // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): FFmpeg array
        packet.data.resize(static_cast<std::size_t>(packet_->size));
        std::memcpy(packet.data.data(), packet_->data, packet.data.size());
        packet.deviceTimeUs = packet_->pts == AV_NOPTS_VALUE
            ? 0
            : av_rescale_q(packet_->pts, stream->time_base, AVRational{1, 1'000'000});
        av_packet_unref(packet_);
        return {};
    }
}

void FfmpegCameraStream::close()
{
    if (context_ != nullptr) {
        avformat_close_input(&context_);
    }
    av_packet_free(&packet_);
    streamIndex_ = -1;
}

void FfmpegCameraStream::interrupt() noexcept
{
    interrupted_.store(true, std::memory_order_relaxed);
}

} // namespace gc::adapters
