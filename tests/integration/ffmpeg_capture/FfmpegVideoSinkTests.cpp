// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The MKV sink against libavformat: frames keep their positions, raw frames become standard JPEGs, Unicode paths.

#include "adapters/ffmpeg/capture/FfmpegVideoSink.h"

#include "support/TemporaryDirectory.h"
#include "support/TestFrames.h"

// FFmpeg's headers are C without extern "C" guards.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

using gc::record::VideoCoding;
using gc::record::VideoFormat;

namespace {

constexpr double rate = 48'000.0;

struct ReadBack {
    AVCodecID codec{AV_CODEC_ID_NONE};
    int width{0};
    int height{0};
    std::vector<std::int64_t> milliseconds;
    std::vector<std::vector<std::byte>> packets;
};

ReadBack readBack(const std::filesystem::path& file)
{
    const auto utf8 = file.u8string();
    const std::string name{utf8.begin(), utf8.end()};
    AVFormatContext* input = nullptr;
    REQUIRE(avformat_open_input(&input, name.c_str(), nullptr, nullptr) == 0);
    REQUIRE(avformat_find_stream_info(input, nullptr) >= 0);
    REQUIRE(input->nb_streams == 1);
    const AVStream* stream = std::span{input->streams, input->nb_streams}.front();
    ReadBack result;
    result.codec = stream->codecpar->codec_id;
    result.width = stream->codecpar->width;
    result.height = stream->codecpar->height;
    AVPacket* packet = av_packet_alloc();
    while (av_read_frame(input, packet) >= 0) {
        result.milliseconds.push_back(av_rescale_q(packet->pts, stream->time_base, AVRational{.num = 1, .den = 1'000}));
        const std::span bytes{packet->data, static_cast<std::size_t>(packet->size)};
        result.packets.emplace_back(std::as_bytes(bytes).begin(), std::as_bytes(bytes).end());
        av_packet_unref(packet);
    }
    av_packet_free(&packet);
    avformat_close_input(&input);
    return result;
}

/// Luma of the top-left pixel after decoding one JPEG (full range).
int decodedLuma(const std::vector<std::byte>& jpeg)
{
    const AVCodec* codec = avcodec_find_decoder(AV_CODEC_ID_MJPEG);
    AVCodecContext* context = avcodec_alloc_context3(codec);
    REQUIRE(avcodec_open2(context, codec, nullptr) == 0);
    AVPacket* packet = av_packet_alloc();
    REQUIRE(av_new_packet(packet, static_cast<int>(jpeg.size())) == 0);
    std::ranges::copy(jpeg, std::as_writable_bytes(std::span{packet->data, jpeg.size()}).begin());
    AVFrame* frame = av_frame_alloc();
    REQUIRE(avcodec_send_packet(context, packet) == 0);
    REQUIRE(avcodec_receive_frame(context, frame) == 0);
    const int luma = *frame->data[0];
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&context);
    return luma;
}

} // namespace

TEST_CASE("MJPEG frames are stored unchanged at their positions", "[ffmpeg][video_sink]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto file = temporary.path() / std::filesystem::path{u8"toma ñ"} / "take_video.mkv";
    std::filesystem::create_directories(file.parent_path());
    const auto jpeg = gc::test::jpegFrame(64, 48, 150, 44, 21).data;
    {
        gc::adapters::FfmpegVideoSink sink;
        REQUIRE(
            sink.open(file,
                    {.width = 64, .height = 48, .fpsNumerator = 30, .fpsDenominator = 1, .coding = VideoCoding::Mjpeg},
                    rate)
                .has_value());
        // 1 ms, 35 ms, 120 ms (a gap), 2 s.
        for (const std::int64_t position : {48, 1'680, 5'760, 96'000}) {
            REQUIRE(sink.write(jpeg, position, true).has_value());
        }
        REQUIRE(sink.close().has_value());
    }
    const auto stored = readBack(file);
    CHECK(stored.codec == AV_CODEC_ID_MJPEG);
    CHECK(stored.width == 64);
    CHECK(stored.height == 48);
    CHECK(stored.milliseconds == std::vector<std::int64_t>{1, 35, 120, 2'000});
    REQUIRE(stored.packets.size() == 4);
    CHECK(stored.packets[2] == jpeg);
}

TEST_CASE("Raw frames become standard full-range JPEGs", "[ffmpeg][video_sink]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto file = temporary.path() / "take_video.mkv";
    const auto [coding, frame] = GENERATE(table<VideoCoding, std::vector<std::byte>>({
        {VideoCoding::Yuyv422, gc::test::yuyvFrame(64, 48, 126, 128, 128).data},
        {VideoCoding::Nv12, gc::test::nv12Frame(64, 48, 126, 128, 128)},
    }));
    {
        gc::adapters::FfmpegVideoSink sink;
        REQUIRE(
            sink.open(
                    file, {.width = 64, .height = 48, .fpsNumerator = 30, .fpsDenominator = 1, .coding = coding}, rate)
                .has_value());
        REQUIRE(sink.write(frame, 0, true).has_value());
        REQUIRE(sink.write(frame, 1'600, true).has_value());
        REQUIRE(sink.close().has_value());
    }
    const auto stored = readBack(file);
    CHECK(stored.codec == AV_CODEC_ID_MJPEG);
    CHECK(stored.milliseconds == std::vector<std::int64_t>{0, 33});
    REQUIRE_FALSE(stored.packets.empty());
    // Limited-range grey 126 is full-range 128.
    CHECK(std::abs(decodedLuma(stored.packets.front()) - 128) <= 2);
}

TEST_CASE("Frames less than a millisecond apart still get increasing times", "[ffmpeg][video_sink]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto file = temporary.path() / "take_video.mkv";
    const auto jpeg = gc::test::jpegFrame(64, 48, 128, 128, 128).data;
    {
        gc::adapters::FfmpegVideoSink sink;
        REQUIRE(
            sink.open(file,
                    {.width = 64, .height = 48, .fpsNumerator = 30, .fpsDenominator = 1, .coding = VideoCoding::Mjpeg},
                    rate)
                .has_value());
        REQUIRE(sink.write(jpeg, 48, true).has_value());
        REQUIRE(sink.write(jpeg, 60, true).has_value());
    } // closed by the destructor
    CHECK(readBack(file).milliseconds == std::vector<std::int64_t>{1, 2});
}

TEST_CASE("A video file that cannot be created is an error", "[ffmpeg][video_sink]")
{
    const gc::test::TemporaryDirectory temporary;
    gc::adapters::FfmpegVideoSink sink;
    const auto opened = sink.open(temporary.path() / "missing-folder" / "take_video.mkv",
        {.width = 64, .height = 48, .fpsNumerator = 30, .fpsDenominator = 1, .coding = VideoCoding::Mjpeg}, rate);
    CHECK_FALSE(opened.has_value());
    CHECK_FALSE(sink.write(gc::test::jpegFrame(64, 48, 1, 2, 3).data, 0, true).has_value());
}
