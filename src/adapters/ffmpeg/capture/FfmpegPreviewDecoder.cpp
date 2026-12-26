// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/ffmpeg/capture/FfmpegPreviewDecoder.h"

// FFmpeg's headers are C without extern "C" guards.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <cmath>
#include <iterator>

namespace gc::adapters {

namespace {

Error decodeError(const char* message)
{
    return Error{.code = ErrorCode::DataLoss, .message = message, .context = {}};
}

/// Even size that fits `width` × `height` into the limits with the same aspect ratio, never larger than the source.
std::pair<int, int> fit(int width, int height, std::uint32_t maxWidth, std::uint32_t maxHeight)
{
    const double scale =
        std::min({1.0, static_cast<double>(maxWidth) / width, static_cast<double>(maxHeight) / height});
    const auto even = [](double value) { return std::max(2, static_cast<int>(std::lround(value)) & ~1); };
    return {even(width * scale), even(height * scale)};
}

} // namespace

FfmpegPreviewDecoder::FfmpegPreviewDecoder()
    : packet_(av_packet_alloc())
    , source_(av_frame_alloc())
    , target_(av_frame_alloc())
    , scaler_(sws_alloc_context())
{}

FfmpegPreviewDecoder::~FfmpegPreviewDecoder()
{
    releaseDecoder();
    sws_free_context(&scaler_);
    av_frame_free(&target_);
    av_frame_free(&source_);
    av_packet_free(&packet_);
}

void FfmpegPreviewDecoder::releaseDecoder()
{
    avcodec_free_context(&codec_);
    rawFormat_ = -1;
}

Expected<void> FfmpegPreviewDecoder::configure(const video::CameraMode& mode)
{
    releaseDecoder();
    mode_ = mode;
    if (packet_ == nullptr || source_ == nullptr || target_ == nullptr || scaler_ == nullptr) {
        return std::unexpected(Error{.code = ErrorCode::ResourceExhausted, .message = "Out of memory", .context = {}});
    }
    switch (mode.format) {
    case video::PixelFormat::Yuyv422: rawFormat_ = AV_PIX_FMT_YUYV422; return {};
    case video::PixelFormat::Nv12: rawFormat_ = AV_PIX_FMT_NV12; return {};
    case video::PixelFormat::Mjpeg: {
        const auto* decoder = avcodec_find_decoder(AV_CODEC_ID_MJPEG);
        codec_ = decoder != nullptr ? avcodec_alloc_context3(decoder) : nullptr;
        if (codec_ == nullptr || avcodec_open2(codec_, decoder, nullptr) < 0) {
            avcodec_free_context(&codec_);
            return std::unexpected(
                Error{.code = ErrorCode::Unimplemented, .message = "No MJPEG decoder", .context = mode.formatName});
        }
        return {};
    }
    case video::PixelFormat::H264:
    case video::PixelFormat::Other: break;
    }
    return std::unexpected(Error{.code = ErrorCode::Unimplemented,
        .message = "The preview cannot show this camera format",
        .context = mode.formatName});
}

Expected<void> FfmpegPreviewDecoder::decode(
    const video::CameraPacket& packet, std::uint32_t maxWidth, std::uint32_t maxHeight, video::PreviewFrame& frame)
{
    av_frame_unref(source_);
    if (codec_ != nullptr) {
        // The packet's bytes are borrowed: without a buffer reference, avcodec_send_packet copies them.
        packet_->data = reinterpret_cast<std::uint8_t*>(const_cast<std::byte*>(packet.data.data())); // NOLINT
        packet_->size = static_cast<int>(packet.data.size());
        const int sent = avcodec_send_packet(codec_, packet_);
        packet_->data = nullptr;
        packet_->size = 0;
        if (sent < 0 || avcodec_receive_frame(codec_, source_) < 0) {
            return std::unexpected(decodeError("Damaged camera frame"));
        }
    } else if (rawFormat_ >= 0) {
        const auto format = static_cast<AVPixelFormat>(rawFormat_);
        const auto width = static_cast<int>(mode_.width);
        const auto height = static_cast<int>(mode_.height);
        if (static_cast<int>(packet.data.size()) < av_image_get_buffer_size(format, width, height, 1)) {
            return std::unexpected(decodeError("Short raw camera frame"));
        }
        av_image_fill_arrays(std::data(source_->data), std::data(source_->linesize),
            reinterpret_cast<const std::uint8_t*>(packet.data.data()), format, width, height, 1); // NOLINT
        source_->width = width;
        source_->height = height;
        source_->format = format;
        source_->color_range = AVCOL_RANGE_MPEG; // raw webcam YUV is limited range
    } else {
        return std::unexpected(
            Error{.code = ErrorCode::FailedPrecondition, .message = "Not configured", .context = {}});
    }

    const auto [width, height] = fit(source_->width, source_->height, maxWidth, maxHeight);
    frame.width = static_cast<std::uint32_t>(width);
    frame.height = static_cast<std::uint32_t>(height);
    frame.pixels.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    av_frame_unref(target_);
    target_->width = width;
    target_->height = height;
    target_->format = AV_PIX_FMT_BGRA;
    target_->color_range = AVCOL_RANGE_JPEG;
    target_->data[0] = frame.pixels.data();
    target_->linesize[0] = width * 4;
    const int scaled = sws_scale_frame(scaler_, target_, source_);
    target_->data[0] = nullptr;
    av_frame_unref(source_);
    if (scaled < 0) {
        return std::unexpected(decodeError("Cannot convert the camera frame"));
    }
    return {};
}

} // namespace gc::adapters
