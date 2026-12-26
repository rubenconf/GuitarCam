// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/ffmpeg/audio/FfmpegBackingLoader.h"

// FFmpeg's headers are C without extern "C" guards.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libavutil/dict.h>
#include <libswresample/swresample.h>
}

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace gc::adapters {

namespace {

/// The song formats GuitarCam opens, as FFmpeg names them: nothing else (playlists, streams) is opened.
constexpr auto allowedFormats = "wav,aiff,flac,mp3,ogg";

struct Deleter {
    void operator()(AVFormatContext* input) const noexcept { avformat_close_input(&input); }
    void operator()(AVCodecContext* decoder) const noexcept { avcodec_free_context(&decoder); }
    void operator()(AVPacket* packet) const noexcept { av_packet_free(&packet); }
    void operator()(AVFrame* frame) const noexcept { av_frame_free(&frame); }
    void operator()(SwrContext* resampler) const noexcept { swr_free(&resampler); }
};
template <typename T>
using Owned = std::unique_ptr<T, Deleter>;

Error ffmpegError(int code, std::string_view what, const std::string& name)
{
    std::array<char, AV_ERROR_MAX_STRING_SIZE> text{};
    av_strerror(code, text.data(), text.size());
    ErrorCode mapped = ErrorCode::InvalidArgument; // whatever else goes wrong, this file cannot be played
    if (code == AVERROR(ENOENT)) {
        mapped = ErrorCode::NotFound;
    } else if (code == AVERROR(EACCES) || code == AVERROR(EPERM)) {
        mapped = ErrorCode::PermissionDenied;
    } else if (code == AVERROR(ENOMEM)) {
        mapped = ErrorCode::ResourceExhausted;
    }
    return Error{.code = mapped, .message = std::string{what} + ": " + text.data(), .context = name};
}

/// Decodes one file into `BackingAudio`.
class Decoding {
public:
    Decoding(std::string name, std::chrono::seconds maxLength)
        : name_(std::move(name))
        , maxLength_(maxLength)
    {}

    Expected<audio::BackingAudio> run(const std::string& path, double sampleRate, const std::stop_token& stop)
    {
        if (const auto opened = open(path); !opened) {
            return std::unexpected(opened.error());
        }
        audio_.sampleRate = sampleRate > 0.0 ? sampleRate : decoder_->sample_rate;
        const auto seconds = static_cast<double>(input_->duration) / AV_TIME_BASE; // negative when unknown
        if (seconds > static_cast<double>(maxLength_.count())) {
            return std::unexpected(tooLong());
        }
        if (seconds > 0.0) { // one second more, so a length slightly off does not move the whole song in memory
            const auto frames = static_cast<std::size_t>((seconds + 1.0) * audio_.sampleRate);
            audio_.left.reserve(frames);
            audio_.right.reserve(frames);
        }
        if (const auto decoded = decode(stop); !decoded) {
            return std::unexpected(decoded.error());
        }
        if (audio_.left.empty()) {
            return std::unexpected(ffmpegError(AVERROR_INVALIDDATA, "The file has no sound", name_));
        }
        if (mono_) {
            audio_.right = audio_.left;
        }
        return std::move(audio_);
    }

private:
    [[nodiscard]] Error tooLong() const
    {
        return Error{.code = ErrorCode::OutOfRange,
            .message = "The song is longer than " + std::to_string(maxLength_.count()) + " s",
            .context = name_};
    }

    Expected<void> open(const std::string& path)
    {
        AVDictionary* options = nullptr;
        av_dict_set(&options, "protocol_whitelist", "file", 0);
        av_dict_set(&options, "format_whitelist", allowedFormats, 0);
        AVFormatContext* input = nullptr;
        const int opened = avformat_open_input(&input, path.c_str(), nullptr, &options);
        av_dict_free(&options);
        if (opened < 0) {
            return std::unexpected(ffmpegError(opened, "Cannot open the song", name_));
        }
        input_.reset(input);
        if (const int found = avformat_find_stream_info(input, nullptr); found < 0) {
            return std::unexpected(ffmpegError(found, "Cannot read the song", name_));
        }
        const AVCodec* codec = nullptr;
        stream_ = av_find_best_stream(input, AVMEDIA_TYPE_AUDIO, -1, -1, &codec, 0);
        if (stream_ < 0) {
            return std::unexpected(ffmpegError(stream_, "The file has no sound", name_));
        }
        const AVStream* stream = std::span{input->streams, input->nb_streams}[static_cast<std::size_t>(stream_)];
        decoder_.reset(avcodec_alloc_context3(codec));
        packet_.reset(av_packet_alloc());
        frame_.reset(av_frame_alloc());
        if (decoder_ == nullptr || packet_ == nullptr || frame_ == nullptr) {
            return std::unexpected(ffmpegError(AVERROR(ENOMEM), "Cannot read the song", name_));
        }
        int ready = avcodec_parameters_to_context(decoder_.get(), stream->codecpar);
        decoder_->pkt_timebase = stream->time_base; // lets it cut the silence MP3 encoders add
        if (ready >= 0) {
            ready = avcodec_open2(decoder_.get(), codec, nullptr);
        }
        if (ready < 0) {
            return std::unexpected(ffmpegError(ready, "Cannot decode the song", name_));
        }
        return {};
    }

    Expected<void> decode(const std::stop_token& stop)
    {
        int read = 0;
        while (read >= 0) {
            if (stop.stop_requested()) {
                return std::unexpected(
                    Error{.code = ErrorCode::Cancelled, .message = "Loading was cancelled", .context = name_});
            }
            read = av_read_frame(input_.get(), packet_.get());
            if (read >= 0 && packet_->stream_index != stream_) {
                av_packet_unref(packet_.get());
                continue;
            }
            // Damaged packets are skipped, as players do; at the end of the file a null packet empties the decoder.
            const int sent = avcodec_send_packet(decoder_.get(), read >= 0 ? packet_.get() : nullptr);
            av_packet_unref(packet_.get());
            if (sent < 0 && sent != AVERROR_INVALIDDATA) {
                return std::unexpected(ffmpegError(sent, "Cannot decode the song", name_));
            }
            while (avcodec_receive_frame(decoder_.get(), frame_.get()) >= 0) {
                if (auto kept = append(frame_.get()); !kept) {
                    return kept;
                }
            }
        }
        if (read != AVERROR_EOF) {
            return std::unexpected(ffmpegError(read, "Cannot read the song", name_));
        }
        return resampler_ != nullptr ? append(nullptr) : Expected<void>{}; // the resampler's last samples
    }

    /// Set up from the first frame: it knows the format the decoder really produces.
    Expected<void> openResampler(const AVFrame& frame)
    {
        format_ = frame.format;
        rate_ = frame.sample_rate;
        channels_ = frame.ch_layout.nb_channels;
        mono_ = channels_ == 1; // copied to both sides later: the resampler would lower it by 3 dB
        AVChannelLayout from{};
        if (frame.ch_layout.order == AV_CHANNEL_ORDER_UNSPEC) {
            av_channel_layout_default(&from, channels_);
        } else if (const int copied = av_channel_layout_copy(&from, &frame.ch_layout); copied < 0) {
            return std::unexpected(ffmpegError(copied, "Cannot read the song", name_));
        }
        AVChannelLayout to{};
        av_channel_layout_default(&to, mono_ ? 1 : 2);
        SwrContext* resampler = nullptr;
        int ready =
            swr_alloc_set_opts2(&resampler, &to, AV_SAMPLE_FMT_FLTP, static_cast<int>(std::lround(audio_.sampleRate)),
                &from, static_cast<AVSampleFormat>(format_), rate_, 0, nullptr);
        av_channel_layout_uninit(&from);
        resampler_.reset(resampler);
        if (ready >= 0) {
            ready = swr_init(resampler);
        }
        if (ready < 0) {
            return std::unexpected(ffmpegError(ready, "Cannot resample the song", name_));
        }
        return {};
    }

    /// Resamples `frame` (null = what the resampler still holds) to the end of the song.
    Expected<void> append(const AVFrame* frame)
    {
        if (frame != nullptr) {
            if (resampler_ == nullptr) {
                if (auto opened = openResampler(*frame); !opened) {
                    return opened;
                }
            }
            if (frame->format != format_ || frame->sample_rate != rate_ || frame->ch_layout.nb_channels != channels_) {
                return std::unexpected(ffmpegError(AVERROR_INVALIDDATA, "The song changes format midway", name_));
            }
        }
        const int samples = frame != nullptr ? frame->nb_samples : 0;
        const int room = swr_get_out_samples(resampler_.get(), samples);
        if (room < 0) {
            return std::unexpected(ffmpegError(room, "Cannot resample the song", name_));
        }
        const std::size_t size = audio_.left.size();
        audio_.left.resize(size + static_cast<std::size_t>(room));
        if (!mono_) {
            audio_.right.resize(audio_.left.size());
        }
        // FFmpeg's untyped planes: the resampler writes 32-bit floats here.
        // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast)
        const std::array<std::uint8_t*, 2> out{
            reinterpret_cast<std::uint8_t*>(std::span{audio_.left}.subspan(size).data()),
            mono_ ? nullptr : reinterpret_cast<std::uint8_t*>(std::span{audio_.right}.subspan(size).data())};
        // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
        const int made =
            swr_convert(resampler_.get(), out.data(), room, frame != nullptr ? frame->extended_data : nullptr, samples);
        if (made < 0) {
            return std::unexpected(ffmpegError(made, "Cannot resample the song", name_));
        }
        audio_.left.resize(size + static_cast<std::size_t>(made));
        if (!mono_) {
            audio_.right.resize(audio_.left.size());
        }
        // The length in the file's header can be missing or wrong.
        if (static_cast<double>(audio_.left.size()) > static_cast<double>(maxLength_.count()) * audio_.sampleRate) {
            return std::unexpected(tooLong());
        }
        return {};
    }

    std::string name_;
    std::chrono::seconds maxLength_;
    Owned<AVFormatContext> input_;
    Owned<AVCodecContext> decoder_;
    Owned<AVPacket> packet_;
    Owned<AVFrame> frame_;
    Owned<SwrContext> resampler_;
    int stream_{-1};
    int format_{-1}; // AVSampleFormat
    int rate_{0};
    int channels_{0};
    bool mono_{false};
    audio::BackingAudio audio_;
};

std::string utf8(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()}; // FFmpeg takes UTF-8 file names on every OS
}

} // namespace

Expected<audio::BackingAudio> FfmpegBackingLoader::load(
    const std::filesystem::path& file, double sampleRate, const std::stop_token& stop) const
{
    const auto name = utf8(file.filename());
    try {
        return Decoding{name, maxLength_}.run(utf8(file), sampleRate, stop);
    } catch (const std::bad_alloc&) {
        return std::unexpected(
            Error{.code = ErrorCode::ResourceExhausted, .message = "Not enough memory for the song", .context = name});
    }
}

} // namespace gc::adapters
