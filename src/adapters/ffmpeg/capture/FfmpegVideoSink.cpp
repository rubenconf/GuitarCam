// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/ffmpeg/capture/FfmpegVideoSink.h"

// FFmpeg's headers are C without extern "C" guards.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavcodec/bsf.h>
#include <libavformat/avformat.h>
#include <libavutil/frame.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstring>
#include <iterator>
#include <memory>
#include <span>
#include <string>

namespace gc::adapters {

namespace {

/// MJPEG quality scale for raw modes: 2 is near-transparent (1 best, 31 worst).
constexpr int mjpegQuality = 2;

Error ffmpegError(int code, std::string_view what, const std::string& file)
{
    std::array<char, AV_ERROR_MAX_STRING_SIZE> text{};
    av_strerror(code, text.data(), text.size());
    ErrorCode mapped = ErrorCode::Unavailable;
    if (code == AVERROR(ENOSPC)) {
        mapped = ErrorCode::ResourceExhausted;
    } else if (code == AVERROR(EACCES) || code == AVERROR(EPERM)) {
        mapped = ErrorCode::PermissionDenied;
    }
    return Error{.code = mapped, .message = std::string{what} + ": " + text.data(), .context = file};
}

} // namespace

FfmpegVideoSink::FfmpegVideoSink() = default;

FfmpegVideoSink::~FfmpegVideoSink()
{
    [[maybe_unused]] const auto closed = close();
}

void FfmpegVideoSink::release()
{
    if (output_ != nullptr) {
        avio_closep(&output_->pb);
        avformat_free_context(output_);
        output_ = nullptr;
    }
    avcodec_free_context(&encoder_);
    sws_free_context(&scaler_);
    av_frame_free(&source_);
    av_frame_free(&converted_);
    av_packet_free(&packet_);
    rawFormat_ = -1;
    lastDts_ = -1;
    started_ = false;
    origin_ = 0;
}

Expected<void> FfmpegVideoSink::open(
    const std::filesystem::path& file, const record::VideoFormat& format, double sampleRate)
{
    release();
    const auto utf8 = file.u8string();
    file_.assign(utf8.begin(), utf8.end()); // FFmpeg takes UTF-8 file names on every OS
    format_ = format;
    sampleRate_ = static_cast<int>(std::lround(sampleRate));
    packet_ = av_packet_alloc();
    if (packet_ == nullptr) {
        return std::unexpected(ffmpegError(AVERROR(ENOMEM), "Out of memory", file_));
    }
    if (const int made = avformat_alloc_output_context2(&output_, nullptr, "matroska", file_.c_str()); made < 0) {
        return std::unexpected(ffmpegError(made, "Cannot create the video file", file_));
    }
    AVStream* stream = avformat_new_stream(output_, nullptr);
    if (stream == nullptr) {
        release();
        return std::unexpected(ffmpegError(AVERROR(ENOMEM), "Out of memory", file_));
    }
    stream->time_base = AVRational{.num = 1, .den = sampleRate_};
    const bool h264 = format.coding == record::VideoCoding::H264;
    if (h264 || format.coding == record::VideoCoding::Mjpeg) {
        stream->codecpar->codec_type = AVMEDIA_TYPE_VIDEO;
        stream->codecpar->codec_id = h264 ? AV_CODEC_ID_H264 : AV_CODEC_ID_MJPEG;
        stream->codecpar->width = static_cast<int>(format.width);
        stream->codecpar->height = static_cast<int>(format.height);
    } else {
        if (auto opened = openEncoder(format, sampleRate_); !opened) {
            release();
            return opened;
        }
        if (const int copied = avcodec_parameters_from_context(stream->codecpar, encoder_); copied < 0) {
            release();
            return std::unexpected(ffmpegError(copied, "Cannot set up the video stream", file_));
        }
    }
    if (const int opened = avio_open(&output_->pb, file_.c_str(), AVIO_FLAG_WRITE); opened < 0) {
        release();
        return std::unexpected(ffmpegError(opened, "Cannot create the video file", file_));
    }
    return h264 ? Expected<void>{} : writeHeader();
}

Expected<void> FfmpegVideoSink::writeHeader()
{
    if (const int written = avformat_write_header(output_, nullptr); written < 0) {
        release();
        return std::unexpected(ffmpegError(written, "Cannot write the video file", file_));
    }
    started_ = true;
    return {};
}

Expected<void> FfmpegVideoSink::startH264(std::span<const std::byte> keyFrame)
{
    struct FilterDeleter {
        void operator()(AVBSFContext* filter) const { av_bsf_free(&filter); }
    };
    AVCodecParameters& codec = *std::span{output_->streams, output_->nb_streams}.front()->codecpar;
    AVBSFContext* made = nullptr;
    int result = av_bsf_alloc(av_bsf_get_by_name("extract_extradata"), &made);
    const std::unique_ptr<AVBSFContext, FilterDeleter> filter{made};
    if (result >= 0) {
        result = avcodec_parameters_copy(filter->par_in, &codec);
    }
    if (result >= 0) {
        result = av_bsf_init(filter.get());
    }
    if (result >= 0) {
        result = av_new_packet(packet_, static_cast<int>(keyFrame.size()));
    }
    if (result >= 0) {
        std::memcpy(packet_->data, keyFrame.data(), keyFrame.size());
        result = av_bsf_send_packet(filter.get(), packet_);
    }
    if (result >= 0) {
        result = av_bsf_receive_packet(filter.get(), packet_);
    }
    if (result < 0) {
        av_packet_unref(packet_);
        return std::unexpected(ffmpegError(result, "Cannot read the camera's H.264 video", file_));
    }
    std::size_t size = 0;
    const std::uint8_t* found = av_packet_get_side_data(packet_, AV_PKT_DATA_NEW_EXTRADATA, &size);
    if (found != nullptr) {
        codec.extradata = static_cast<std::uint8_t*>(av_mallocz(size + AV_INPUT_BUFFER_PADDING_SIZE));
        if (codec.extradata != nullptr) {
            std::memcpy(codec.extradata, found, size);
            codec.extradata_size = static_cast<int>(size);
        }
    }
    av_packet_unref(packet_);
    if (codec.extradata == nullptr) {
        return std::unexpected(Error{.code = ErrorCode::DataLoss,
            .message = "The camera's H.264 video does not start with a key frame",
            .context = file_});
    }
    return writeHeader();
}

Expected<void> FfmpegVideoSink::openEncoder(const record::VideoFormat& format, int sampleRate)
{
    rawFormat_ = format.coding == record::VideoCoding::Yuyv422 ? AV_PIX_FMT_YUYV422 : AV_PIX_FMT_NV12;
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
    encoder_ = codec != nullptr ? avcodec_alloc_context3(codec) : nullptr;
    source_ = av_frame_alloc();
    converted_ = av_frame_alloc();
    scaler_ = sws_alloc_context();
    if (encoder_ == nullptr || source_ == nullptr || converted_ == nullptr || scaler_ == nullptr) {
        return std::unexpected(
            Error{.code = ErrorCode::Unimplemented, .message = "No MJPEG encoder", .context = file_});
    }
    encoder_->width = static_cast<int>(format.width);
    encoder_->height = static_cast<int>(format.height);
    encoder_->pix_fmt = AV_PIX_FMT_YUV422P;
    encoder_->color_range = AVCOL_RANGE_JPEG;
    encoder_->time_base = AVRational{.num = 1, .den = sampleRate};
    encoder_->flags |= AV_CODEC_FLAG_QSCALE;
    encoder_->global_quality = FF_QP2LAMBDA * mjpegQuality;
    // Camera heights such as 1080 are not multiples of 16; FFmpeg's own decoder (finalize) reads them.
    encoder_->strict_std_compliance = FF_COMPLIANCE_UNOFFICIAL;
    if (const int opened = avcodec_open2(encoder_, codec, nullptr); opened < 0) {
        return std::unexpected(ffmpegError(opened, "Cannot start the MJPEG encoder", file_));
    }
    converted_->width = encoder_->width;
    converted_->height = encoder_->height;
    converted_->format = AV_PIX_FMT_YUV422P;
    converted_->color_range = AVCOL_RANGE_JPEG;
    if (const int allocated = av_frame_get_buffer(converted_, 0); allocated < 0) {
        return std::unexpected(ffmpegError(allocated, "Out of memory", file_));
    }
    return {};
}

Expected<void> FfmpegVideoSink::write(std::span<const std::byte> frame, std::int64_t positionSamples, bool key)
{
    if (output_ == nullptr) {
        return std::unexpected(Error{.code = ErrorCode::FailedPrecondition, .message = "Not open", .context = file_});
    }
    if (!started_) {
        if (auto begun = startH264(frame); !begun) {
            return begun;
        }
        origin_ = std::min<std::int64_t>(0, positionSamples); // the file cannot hold negative times
    }
    if (encoder_ != nullptr) {
        return encode(frame, positionSamples);
    }
    if (const int made = av_new_packet(packet_, static_cast<int>(frame.size())); made < 0) {
        return std::unexpected(ffmpegError(made, "Out of memory", file_));
    }
    std::memcpy(packet_->data, frame.data(), frame.size());
    packet_->pts = positionSamples - origin_;
    packet_->dts = packet_->pts;
    packet_->flags |= key ? AV_PKT_FLAG_KEY : 0;
    packet_->time_base = AVRational{.num = 1, .den = sampleRate_};
    return writePacket();
}

Expected<void> FfmpegVideoSink::encode(std::span<const std::byte> frame, std::int64_t positionSamples)
{
    const auto format = static_cast<AVPixelFormat>(rawFormat_);
    if (static_cast<int>(frame.size()) < av_image_get_buffer_size(format, encoder_->width, encoder_->height, 1)) {
        return std::unexpected(
            Error{.code = ErrorCode::DataLoss, .message = "Short raw camera frame", .context = file_});
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): FFmpeg reads the bytes as uint8_t
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(frame.data());
    av_image_fill_arrays(
        std::data(source_->data), std::data(source_->linesize), bytes, format, encoder_->width, encoder_->height, 1);
    source_->width = encoder_->width;
    source_->height = encoder_->height;
    source_->format = format;
    source_->color_range = AVCOL_RANGE_MPEG; // raw webcam YUV is limited range
    const int scaled = sws_scale_frame(scaler_, converted_, source_);
    std::ranges::fill(source_->data, nullptr);
    if (scaled < 0) {
        return std::unexpected(ffmpegError(scaled, "Cannot convert the camera frame", file_));
    }
    converted_->pts = positionSamples;
    if (const int sent = avcodec_send_frame(encoder_, converted_); sent < 0) {
        return std::unexpected(ffmpegError(sent, "Cannot compress the camera frame", file_));
    }
    return drainEncoder();
}

Expected<void> FfmpegVideoSink::drainEncoder()
{
    while (true) {
        const int received = avcodec_receive_packet(encoder_, packet_);
        if (received == AVERROR(EAGAIN) || received == AVERROR_EOF) {
            return {};
        }
        if (received < 0) {
            return std::unexpected(ffmpegError(received, "Cannot compress the camera frame", file_));
        }
        packet_->time_base = encoder_->time_base;
        if (auto written = writePacket(); !written) {
            return written;
        }
    }
}

Expected<void> FfmpegVideoSink::writePacket()
{
    AVStream* stream = std::span{output_->streams, output_->nb_streams}.front();
    av_packet_rescale_ts(packet_, packet_->time_base, stream->time_base);
    // Matroska counts milliseconds: two frames less than 1 ms apart would share a time, which muxers refuse.
    if (packet_->dts <= lastDts_) {
        packet_->dts = lastDts_ + 1;
        packet_->pts = packet_->dts;
    }
    lastDts_ = packet_->dts;
    packet_->stream_index = 0;
    const int written = av_write_frame(output_, packet_);
    av_packet_unref(packet_);
    if (written < 0) {
        return std::unexpected(ffmpegError(written, "Cannot write the video file", file_));
    }
    return {};
}

Expected<void> FfmpegVideoSink::close()
{
    if (output_ == nullptr) {
        return {};
    }
    Expected<void> result;
    if (encoder_ != nullptr && avcodec_send_frame(encoder_, nullptr) >= 0) {
        result = drainEncoder();
    }
    if (const int trailer = started_ ? av_write_trailer(output_) : 0; trailer < 0 && result) {
        result = std::unexpected(ffmpegError(trailer, "Cannot complete the video file", file_));
    }
    if (const int closed = avio_closep(&output_->pb); closed < 0 && result) {
        result = std::unexpected(ffmpegError(closed, "Cannot complete the video file", file_));
    }
    release();
    return result;
}

} // namespace gc::adapters
