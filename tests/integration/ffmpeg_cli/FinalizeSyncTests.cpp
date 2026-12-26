// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// End to end with the real ffmpeg: a synthetic take (a bright frame and a click for the same event, written where the
// sync model says each stream has it) is finalized, and the MP4 must show the flash and play the click at the same
// instant, with the promised format.

#include "adapters/ffmpeg/capture/FfmpegVideoSink.h"
#include "adapters/ffmpeg/cli/FfmpegMediaFinalizer.h"
#include "adapters/juce/audio_files/JuceAudioFileWriters.h"
#include "adapters/os/ChildProcess.h"
#include "core/audio/AudioEngine.h"
#include "core/record/FinalizePlan.h"
#include "core/record/StemWriter.h"
#include "core/record/SyncModel.h"
#include "core/record/TakeFolder.h"
#include "core/record/TakeRecovery.h"
#include "core/record/VideoRecorder.h"
#include "support/FakeAudioDevice.h"
#include "support/TemporaryDirectory.h"
#include "support/TestFrames.h"

// FFmpeg's headers are C without extern "C" guards.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

constexpr double rate = 48'000.0;
constexpr std::int64_t framePeriod = 1'600; // 30 fps
constexpr std::int64_t firstFrame = 4'800;  // the camera's first frame came 100 ms into the take
constexpr int flashFrame = 27;
constexpr std::int64_t clickLength = 48;

std::string utf8(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

/// What the MP4 holds.
struct Probe {
    AVCodecID videoCodec{AV_CODEC_ID_NONE};
    int pixelFormat{-1};
    AVColorRange colorRange{AVCOL_RANGE_UNSPECIFIED};
    AVColorSpace colorSpace{AVCOL_SPC_UNSPECIFIED};
    AVRational frameRate{};
    AVCodecID audioCodec{AV_CODEC_ID_NONE};
    int sampleRate{0};
    std::optional<double> flashSeconds; ///< first bright frame
    std::optional<double> clickSeconds; ///< first loud sample
    int videoFrames{0};
};

/// Decodes one stream, calling `onFrame` for every frame.
template <typename OnFrame>
void decode(const std::string& file, AVMediaType type, OnFrame onFrame)
{
    AVFormatContext* input = nullptr;
    REQUIRE(avformat_open_input(&input, file.c_str(), nullptr, nullptr) == 0);
    REQUIRE(avformat_find_stream_info(input, nullptr) >= 0);
    const int index = av_find_best_stream(input, type, -1, -1, nullptr, 0);
    REQUIRE(index >= 0);
    const AVStream* stream = std::span{input->streams, input->nb_streams}[static_cast<std::size_t>(index)];
    const AVCodec* codec = avcodec_find_decoder(stream->codecpar->codec_id);
    AVCodecContext* context = avcodec_alloc_context3(codec);
    REQUIRE(avcodec_parameters_to_context(context, stream->codecpar) >= 0);
    context->pkt_timebase = stream->time_base;
    REQUIRE(avcodec_open2(context, codec, nullptr) == 0);
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    const auto drain = [&] {
        while (avcodec_receive_frame(context, frame) == 0) {
            onFrame(*stream, *frame);
            av_frame_unref(frame);
        }
    };
    while (av_read_frame(input, packet) >= 0) {
        if (packet->stream_index == index) {
            REQUIRE(avcodec_send_packet(context, packet) == 0);
            drain();
        }
        av_packet_unref(packet);
    }
    avcodec_send_packet(context, nullptr);
    drain();
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&context);
    avformat_close_input(&input);
}

/// When the first loud sample of one side sounds, in seconds.
std::optional<double> firstLoud(const std::string& file, std::size_t side)
{
    std::optional<double> seconds;
    decode(file, AVMEDIA_TYPE_AUDIO, [&](const AVStream& stream, const AVFrame& frame) {
        if (seconds) {
            return;
        }
        REQUIRE(frame.format == AV_SAMPLE_FMT_FLTP);
        const std::span sides{frame.extended_data, static_cast<std::size_t>(frame.ch_layout.nb_channels)};
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): FFmpeg's planar float audio
        const auto* data = reinterpret_cast<const float*>(sides[side]);
        const std::span samples{data, static_cast<std::size_t>(frame.nb_samples)};
        for (std::size_t i = 0; i < samples.size(); ++i) {
            if (std::abs(samples[i]) > 0.3F) {
                seconds = (static_cast<double>(frame.best_effort_timestamp) * av_q2d(stream.time_base)) +
                    (static_cast<double>(i) / frame.sample_rate);
                return;
            }
        }
    });
    return seconds;
}

struct CodedFrame {
    std::vector<std::byte> data;
    bool key{false};
};

/// What a phone sends: dark pictures and a bright one, as H.264 without B-frames and a key frame every second.
std::vector<CodedFrame> h264Video(const std::filesystem::path& folder, int flash, int frames)
{
    const auto file = utf8(folder / "phone.h264");
    const auto made = gc::adapters::ChildProcess::run(
        std::vector<std::string>{gc::adapters::locateFfmpeg({}), "-loglevel", "error", "-f", "lavfi", "-i",
            "color=c=black:s=64x48:r=30,drawbox=c=white:t=fill:enable='eq(n," + std::to_string(flash) + ")'",
            "-frames:v", std::to_string(frames), "-c:v", "libx264", "-bf", "0", "-g", "30", "-pix_fmt", "yuv420p",
            file},
        [](std::string_view) {}, [] { return false; });
    REQUIRE(made.has_value());
    REQUIRE(made->exitCode == 0);
    AVFormatContext* input = nullptr;
    REQUIRE(avformat_open_input(&input, file.c_str(), nullptr, nullptr) == 0);
    std::vector<CodedFrame> coded;
    AVPacket* packet = av_packet_alloc();
    while (av_read_frame(input, packet) >= 0) {
        const auto bytes = std::as_bytes(std::span{packet->data, static_cast<std::size_t>(packet->size)});
        coded.push_back({.data = {bytes.begin(), bytes.end()}, .key = (packet->flags & AV_PKT_FLAG_KEY) != 0});
        av_packet_unref(packet);
    }
    av_packet_free(&packet);
    avformat_close_input(&input);
    std::filesystem::remove(folder / "phone.h264");
    return coded;
}

Probe probe(const std::filesystem::path& path)
{
    const std::string file = utf8(path);
    Probe result;
    {
        AVFormatContext* input = nullptr;
        REQUIRE(avformat_open_input(&input, file.c_str(), nullptr, nullptr) == 0);
        REQUIRE(avformat_find_stream_info(input, nullptr) >= 0);
        for (const AVStream* stream : std::span{input->streams, input->nb_streams}) {
            const AVCodecParameters& codec = *stream->codecpar;
            if (codec.codec_type == AVMEDIA_TYPE_VIDEO) {
                result.videoCodec = codec.codec_id;
                result.pixelFormat = codec.format;
                result.colorRange = codec.color_range;
                result.colorSpace = codec.color_space;
                result.frameRate = stream->avg_frame_rate;
            } else if (codec.codec_type == AVMEDIA_TYPE_AUDIO) {
                result.audioCodec = codec.codec_id;
                result.sampleRate = codec.sample_rate;
            }
        }
        avformat_close_input(&input);
    }
    decode(file, AVMEDIA_TYPE_VIDEO, [&](const AVStream& stream, const AVFrame& frame) {
        ++result.videoFrames;
        if (!result.flashSeconds && *frame.data[0] > 128) {
            result.flashSeconds = static_cast<double>(frame.best_effort_timestamp) * av_q2d(stream.time_base);
        }
    });
    result.clickSeconds = firstLoud(file, 0);
    return result;
}

} // namespace

TEST_CASE("A finalized take shows the flash and plays the click together", "[ffmpeg][finalize][sync]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto folder = temporary.path() / std::filesystem::path{u8"toma ñ"};
    std::filesystem::create_directories(folder);

    // Lout 240, Lin 192, chain 64 samples, no offsets.
    const auto delays = gc::record::streamDelays({.output = 240, .input = 192, .chain = 64}, {}, rate);
    // The event: the take time at which the flash frame's position is τ + Dv.
    const std::int64_t event = firstFrame + (flashFrame * framePeriod) - delays.video;

    // The video: 90 frames at 30 fps from 100 ms on, with a 10-frame gap (a slow camera), the flash at frame 27.
    gc::adapters::FfmpegVideoSink sink;
    REQUIRE(
        sink.open(folder / "take_video.mkv",
                {.width = 64,
                    .height = 48,
                    .fpsNumerator = 30,
                    .fpsDenominator = 1,
                    .coding = gc::record::VideoCoding::Mjpeg},
                rate)
            .has_value());
    const auto dark = gc::test::jpegFrame(64, 48, 20, 128, 128).data;
    const auto bright = gc::test::jpegFrame(64, 48, 230, 128, 128).data;
    for (int frame = 0; frame < 90; ++frame) {
        if (frame >= 60 && frame < 70) {
            continue;
        }
        REQUIRE(sink.write(frame == flashFrame ? bright : dark, firstFrame + (frame * framePeriod), true).has_value());
    }
    REQUIRE(sink.close().has_value());

    // The processed stem: silence with a click at τ + Di, 3.5 s long.
    gc::adapters::JuceAudioFileWriters writers;
    {
        auto stem = writers.createWav(folder / "instrument.wav", rate, 2);
        REQUIRE(stem.has_value());
        std::vector<float> samples(static_cast<std::size_t>(3.5 * rate), 0.0F);
        std::fill_n(samples.begin() + event + delays.instrument, clickLength, 0.8F);
        REQUIRE((*stem)->write(samples, samples).has_value());
    }

    const auto plan = gc::record::planFinalize({.sampleRate = rate,
        .video = gc::record::VideoInput{.file = folder / "take_video.mkv",
            .delay = delays.video,
            .firstPosition = firstFrame,
            .fpsNumerator = 30,
            .fpsDenominator = 1},
        .mix = {{.file = folder / "instrument.wav", .delay = delays.instrument}},
        .output = folder / "take.mp4"});
    REQUIRE(plan.has_value());
    gc::adapters::FfmpegMediaFinalizer finalizer{gc::adapters::locateFfmpeg({})};
    double lastProgress = 0.0;
    const auto outcome =
        finalizer.finalize(*plan, [&](double seconds) { lastProgress = seconds; }, [] { return false; });
    if (!outcome) {
        FAIL(outcome.error().message << "\n" << outcome.error().context);
    }
    CHECK(outcome->duplicatedFrames >= 9); // the gap was filled to keep 30 fps
    CHECK(lastProgress > 2.0);

    const auto mp4 = probe(folder / "take.mp4");
    CHECK(mp4.videoCodec == AV_CODEC_ID_H264);
    CHECK(mp4.pixelFormat == AV_PIX_FMT_YUV420P);
    CHECK(mp4.colorRange == AVCOL_RANGE_MPEG);
    CHECK(mp4.colorSpace == AVCOL_SPC_BT709);
    CHECK(av_cmp_q(mp4.frameRate, AVRational{.num = 30, .den = 1}) == 0);
    CHECK(mp4.audioCodec == AV_CODEC_ID_AAC);
    CHECK(mp4.sampleRate == 48'000);
    CHECK(mp4.videoFrames >= 88); // about 3 s at 30 fps, the gap included
    REQUIRE(mp4.flashSeconds.has_value());
    REQUIRE(mp4.clickSeconds.has_value());
    // The flash is frame 27 counted from the video's first frame: 0.9 s.
    CHECK(*mp4.flashSeconds == Catch::Approx(0.9).margin(0.001));
    CHECK(*mp4.clickSeconds == Catch::Approx(*mp4.flashSeconds).margin(0.003));
}

TEST_CASE("A phone's video that arrives late and starts before the take is in sync in the result",
    "[ffmpeg][finalize][sync][phone]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto& folder = temporary.path();
    constexpr std::int64_t frameNs = 33'333'333;
    constexpr std::int64_t takeStartNs = 5'000'000'000;
    constexpr std::int64_t firstFrameNs = takeStartNs - 987'000'000; // back to a key frame, between two audio blocks
    constexpr int flash = 75;                                        // about 1.5 s into the take
    constexpr int sent = 90;                                         // the phone goes away after 2 s
    constexpr double takeSeconds = 4.0;

    const auto video = h264Video(folder, flash, sent);
    REQUIRE(video.size() == static_cast<std::size_t>(sent));
    gc::RecordingTap audioTap{rate, 0.1, 1'024};
    gc::VideoTap videoTap{256};
    gc::adapters::FfmpegVideoSink sink;
    gc::record::TakeMetadata metadata;
    metadata.sampleRate = rate;
    metadata.latencies = {.output = 240, .input = 192, .chain = 64};
    metadata.camera = gc::record::TakeCamera{.name = "Phone",
        .format = {.width = 64,
            .height = 48,
            .fpsNumerator = 30,
            .fpsDenominator = 1,
            .coding = gc::record::VideoCoding::H264},
        .firstPosition = std::nullopt};
    REQUIRE(sink.open(folder / gc::record::take_files::video, metadata.camera->format, rate).has_value());
    gc::record::VideoRecorder recorder{audioTap, videoTap, sink, rate, metadata.camera->format.coding};
    audioTap.startSample = 0;
    for (std::int64_t block = 0; block < 400; ++block) { // the whole take is over
        REQUIRE(
            audioTap.clock.try_push({.samplePosition = block * 480, .hostTimeNs = takeStartNs + (block * 10'000'000)}));
    }
    for (std::size_t i = 0; i < video.size(); ++i) { // and only now its video arrives
        REQUIRE(videoTap.packets.try_push({.data = video[i].data,
            .timeNs = firstFrameNs + (static_cast<std::int64_t>(i) * frameNs),
            .key = video[i].key}));
    }
    recorder.finish();
    REQUIRE_FALSE(recorder.failed());
    metadata.camera->firstPosition = recorder.stats().firstPosition;
    CHECK(metadata.camera->firstPosition == -47'376);

    const auto delays = gc::record::streamDelays(metadata.latencies, {}, rate);
    const double flashTime = static_cast<double>((firstFrameNs - takeStartNs) + (flash * frameNs)) * 1e-9;
    const auto event = std::llround(flashTime * rate) - delays.video;
    gc::adapters::JuceAudioFileWriters writers;
    {
        auto stem = writers.createWav(folder / gc::record::take_files::processedStem, rate, 2);
        REQUIRE(stem.has_value());
        std::vector<float> samples(static_cast<std::size_t>(takeSeconds * rate), 0.0F);
        std::fill_n(samples.begin() + event + delays.instrument, clickLength, 0.8F);
        REQUIRE((*stem)->write(samples, samples).has_value());
    }

    const auto plan = gc::record::planFinalize(gc::record::finalizeRequest(folder, metadata));
    REQUIRE(plan.has_value());
    gc::adapters::FfmpegMediaFinalizer finalizer{gc::adapters::locateFfmpeg({})};
    const auto outcome = finalizer.finalize(*plan, [](double) {}, [] { return false; });
    if (!outcome) {
        FAIL(outcome.error().message << "\n" << outcome.error().context);
    }
    const auto mp4 = probe(folder / gc::record::take_files::output);
    CHECK(mp4.colorSpace == AVCOL_SPC_BT709);
    CHECK(mp4.colorRange == AVCOL_RANGE_MPEG);
    REQUIRE(mp4.flashSeconds.has_value());
    REQUIRE(mp4.clickSeconds.has_value());
    CHECK(*mp4.clickSeconds == Catch::Approx(flashTime).margin(0.003));
    CHECK(
        *mp4.flashSeconds == Catch::Approx(flashTime).margin(0.018)); // half a frame: the frames go to a steady 30 fps
    CHECK(mp4.videoFrames >= 118); // the last picture stays while the sound goes on to the end
    CHECK(mp4.videoFrames <= 121);
}

TEST_CASE("Playing on the beat of the song is on the beat in the take", "[ffmpeg][finalize][sync][backing]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto& folder = temporary.path();
    constexpr std::int64_t outputLatency = 480;
    constexpr std::int64_t inputLatency = 432;
    constexpr std::int64_t songStart = 10'000; // the playhead
    constexpr std::int64_t beat = 40'000;      // in the song, on its left side only
    constexpr std::size_t block = 512;
    constexpr int blocks = 150; // 1.6 s

    gc::audio::AudioEngine engine;
    gc::test::FakeAudioDevice device{
        {.sampleRate = rate, .maxBlockFrames = block, .inputChannels = 2, .outputChannels = 2}};
    REQUIRE(device.open("", engine).has_value());
    engine.setTrackInput(gc::audio::InputSource::stereo(0, 1));
    auto song = std::make_unique<gc::audio::BackingAudio>();
    song->sampleRate = rate;
    song->left.assign(100'000, 0.0F);
    song->right.assign(100'000, 0.0F);
    std::fill_n(song->left.begin() + beat, clickLength, 0.8F);
    engine.setBacking(std::move(song));
    device.runBlock(block);

    gc::record::TakeMetadata metadata;
    metadata.sampleRate = rate;
    metadata.latencies = {.output = outputLatency, .input = inputLatency, .chain = 0};
    metadata.backing = gc::record::TakeBacking{.file = "song", .startSeconds = songStart / rate, .plugins = {}};
    gc::RecordingTap tap{rate, 2.0, 1'024, songStart};
    REQUIRE(tap.backing.has_value());
    engine.startRecording(tap);
    // The player hears the beat `outputLatency` after the engine plays it and strikes then, on the right side only; the
    // engine gets it `inputLatency` later.
    constexpr std::int64_t strike = beat - songStart + outputLatency + inputLatency;
    for (int i = 0; i < blocks; ++i) {
        for (std::size_t frame = 0; frame < block; ++frame) {
            const auto position = static_cast<std::int64_t>((static_cast<std::size_t>(i) * block) + frame);
            device.input(1)[frame] = position >= strike && position < strike + clickLength ? 0.8F : 0.0F;
        }
        device.runBlock(block);
    }
    engine.stopRecording();

    gc::adapters::JuceAudioFileWriters writers;
    std::vector<gc::record::Stem> stems;
    stems.push_back({.queue = tap.processed,
        .file = writers.createWav(folder / gc::record::take_files::processedStem, rate, 2).value()});
    stems.push_back({.queue = tap.backing->queue,
        .file = writers.createWav(folder / gc::record::take_files::backingStem, rate, 2).value()});
    gc::record::StemWriter{std::move(stems)}.finish();

    const auto plan = gc::record::planFinalize(gc::record::finalizeRequest(folder, metadata));
    REQUIRE(plan.has_value());
    gc::adapters::FfmpegMediaFinalizer finalizer{gc::adapters::locateFfmpeg({})};
    const auto outcome = finalizer.finalize(*plan, [](double) {}, [] { return false; });
    if (!outcome) {
        FAIL(outcome.error().message << "\n" << outcome.error().context);
    }

    const auto mp4 = utf8(folder / gc::record::take_files::output);
    const auto heard = firstLoud(mp4, 0);
    const auto played = firstLoud(mp4, 1);
    REQUIRE(heard.has_value());
    REQUIRE(played.has_value());
    CHECK(*heard == Catch::Approx((beat - songStart) / rate).margin(0.001)); // the take starts at the playhead
    CHECK(*played == Catch::Approx(*heard).margin(0.001));
}
