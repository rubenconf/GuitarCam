// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Whole takes with a real browser as the phone: the page, the server, the recorder and ffmpeg. Hidden: they need Chrome
// or Edge and last as long as their takes. Run:  gc_phone_end_to_end_tests "[browser]"
//
// For the sync, the page's camera is replaced by a drawing that flashes at moments of the PC's wall clock, and the
// sound device plays bursts into the input at the same moments. Both are then looked for in the MP4.

#include "adapters/ffmpeg/capture/FfmpegPreviewDecoder.h"
#include "adapters/ffmpeg/capture/FfmpegVideoSink.h"
#include "adapters/ffmpeg/cli/FfmpegMediaFinalizer.h"
#include "adapters/juce/audio_files/JuceAudioFileWriters.h"
#include "adapters/juce/store/JuceTakeMetadataStore.h"
#include "adapters/net/phone/PhoneHttpServer.h"
#include "adapters/os/ChildProcess.h"
#include "core/record/TakeFolder.h"
#include "core/video/VideoCapture.h"
#include "integration/phone_end_to_end/Browser.h"
#include "support/TestFrames.h"
#include "unit/application/AppHarness.h"

// FFmpeg's headers are C without extern "C" guards.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <format>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;
using gc::application::CameraStatus;
using gc::audio::TransportState;

namespace {

constexpr double rate = 48'000.0;
constexpr std::size_t blockFrames = 128;
/// The period does not divide into video frames, so that flashes fall at every point between two of them.
constexpr std::int64_t periodMs = 1'370;
constexpr std::int64_t flashMs = 200;

/// What replaces the phone's camera: grey with something that moves, white during the flash. It films in 1080p at
/// 30 fps unless the page was told another best before (`cameraThatGives`). Like a real camera it works on its own,
/// in a worker, so that a busy page does not delay it.
const std::string flashingCamera = std::format(R"js(
const filming = `
let width, height, fps;
async function film(writable) {{
  const writer = writable.getWriter();
  let next = performance.now();
  for (let n = 0; ; ++n) {{
    await new Promise((done) => setTimeout(done, Math.max(0, next - performance.now())));
    next += 1000 / fps;
    const luma = width * height;
    const picture = new Uint8Array(luma * 3 / 2).fill(128);
    picture.fill(Date.now() % {} < {} ? 235 : 48, 0, luma);
    picture.fill(128, (n * 8) % width, (n * 8) % width + 40);
    const frame = new VideoFrame(picture, {{ format: 'I420', codedWidth: width, codedHeight: height,
      timestamp: Math.round(performance.now() * 1000) }});
    await writer.write(frame).catch(() => close());
  }}
}}
onmessage = ({{ data }}) => {{
  [width, height, fps] = data.sides;
  if (data.writable) film(data.writable);
}}`;
navigator.mediaDevices.getUserMedia = async (wanted) => {{
  const formats = window.cameraFormats ?? [window.cameraGives ?? [1920, 1080, 30]];
  let given;
  const closest = (asked) => {{
    const fits = formats.filter((format) => format[2] >= (asked.frameRate.min ?? 0));
    if (fits.length === 0) throw new DOMException('no such frame rate', 'OverconstrainedError');
    const best = fits.reduce((largest, format) => (format[0] > largest[0] ? format : largest));
    const scale = Math.min(1, asked.width.ideal / best[0]);
    given = [best[0] * scale, best[1] * scale, Math.min(best[2], asked.frameRate.ideal)];
    return window.heldUpright ? [given[1], given[0], given[2]] : given;
  }};
  const track = new MediaStreamTrackGenerator({{ kind: 'video' }});
  const worker = new Worker(URL.createObjectURL(new Blob([filming], {{ type: 'text/javascript' }})));
  worker.postMessage({{ sides: closest(wanted.video), writable: track.writable }}, [track.writable]);
  track.getSettings = () => ({{ width: given[0], height: given[1], frameRate: given[2] }});
  track.getCapabilities = () => ({{ frameRate: {{ max: Math.max(...formats.map((format) => format[2])) }} }});
  track.applyConstraints = async (asked) => worker.postMessage({{ sides: closest(asked) }});
  return new MediaStream([track]);
}};
)js",
    periodMs, flashMs);

std::string cameraThatGives(int width, int height, int fps)
{
    return flashingCamera + std::format("window.cameraGives = [{}, {}, {}];\n", width, height, fps);
}

/// An encoder that has time for only half of the pictures larger than 1080p.
const std::string slowEncoder = R"js(
window.VideoEncoder = class extends VideoEncoder {
  configure(config) { this.large = config.width > 1920; this.asked = 0; super.configure(config); }
  get encodeQueueSize() { return this.large && ++this.asked % 2 ? 99 : super.encodeQueueSize; }
};
)js";

/// `sleepFor(ms)` does to the page what locking a phone does: nothing runs, and `performance.now()` stands still.
const std::string sleepyPhone = R"js(
let sleptMs = 0;
const awake = performance.now.bind(performance);
performance.now = () => awake() - sleptMs;
const nextFrame = HTMLVideoElement.prototype.requestVideoFrameCallback;
HTMLVideoElement.prototype.requestVideoFrameCallback = function (heard) {
  return nextFrame.call(this, (now, about) => heard(now - sleptMs, {
    captureTime: about.captureTime && about.captureTime - sleptMs,
    presentationTime: about.presentationTime - sleptMs }));
};
window.sleepFor = (ms) => {
  const end = awake() + ms;
  while (awake() < end) {}
  sleptMs += ms;
};
)js";

/// Counts the encoders, and `loseEncoder()` takes the present one away, as a locked phone does.
const std::string fragileEncoder = R"js(
window.encoders = 0;
window.VideoEncoder = class extends VideoEncoder {
  constructor(init) {
    super(init);
    ++window.encoders;
    window.loseEncoder = () => { this.close(); init.error(new DOMException('lost', 'EncodingError')); };
  }
};
)js";

/// Gives H.264 with lengths instead of start codes, whatever the page asks for.
const std::string stubbornEncoder = R"js(
window.VideoEncoder = class extends VideoEncoder {
  configure(config) { super.configure({ ...config, avc: { format: 'avc' } }); }
};
)js";

/// A webcam that gives its frames at the right moments: grey ones, and white ones during the flash.
class FlashingWebcam final : public gc::video::CameraStream {
public:
    gc::Expected<void> open(const std::string& /*deviceId*/, const gc::video::CameraMode& mode) override
    {
        const auto width = static_cast<int>(mode.width);
        const auto height = static_cast<int>(mode.height);
        grey_ = gc::test::jpegFrame(width, height, 48, 128, 128);
        white_ = gc::test::jpegFrame(width, height, 235, 128, 128);
        period_ = std::chrono::nanoseconds{std::llround(1e9 / mode.fps.perSecond())};
        next_ = std::chrono::steady_clock::now();
        interrupted_ = false;
        return {};
    }
    gc::Expected<void> read(gc::video::CameraPacket& packet) override
    {
        next_ = std::max(next_ + period_, std::chrono::steady_clock::now() - period_);
        std::this_thread::sleep_until(next_);
        if (interrupted_) {
            return std::unexpected(gc::Error{.code = gc::ErrorCode::Cancelled, .message = "Stopped", .context = {}});
        }
        const auto now =
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch());
        packet = now.count() % periodMs < flashMs ? white_ : grey_;
        return {};
    }
    void close() override {}
    void interrupt() noexcept override { interrupted_ = true; }

private:
    gc::video::CameraPacket grey_;
    gc::video::CameraPacket white_;
    std::chrono::nanoseconds period_{};
    std::chrono::steady_clock::time_point next_;
    std::atomic<bool> interrupted_{false};
};

/// The application with the real recorder, server and ffmpeg. Its sound device is a thread that keeps real time.
struct RealApp {
    gc::test::App app;
    FlashingWebcam webcam;
    gc::test::TemporaryDirectory certificate;
    gc::adapters::PhoneHttpServer server{{.certificateFolder = certificate.path(), .address = "127.0.0.1", .port = 0}};
    gc::adapters::FfmpegPreviewDecoder previewDecoder;
    gc::adapters::JuceAudioFileWriters audioFiles;
    gc::adapters::FfmpegVideoSink videoSink;
    gc::adapters::FfmpegMediaFinalizer finalizer{gc::adapters::locateFfmpeg({})};
    gc::adapters::JuceTakeMetadataStore takes;
    std::jthread sound;

    RealApp()
    {
        REQUIRE(app.controller.start() == gc::application::StartOutcome::Started);
        app.controller.run(gc::application::AppServices{.log = app.log,
            .store = app.store,
            .audioDevice = app.device,
            .engine = app.engine,
            .backingLoader = app.backingLoader,
            .pluginHost = app.pluginHost,
            .cameraCatalog = app.cameras,
            .cameraStream = webcam,
            .phoneServer = server,
            .previewDecoder = previewDecoder,
            .preview = app.preview,
            .recording = {.audioFiles = audioFiles,
                .videoSink = videoSink,
                .finalizer = finalizer,
                .metadata = takes,
                .power = app.power,
                .defaultTakesFolder = app.takesFolder.path(),
                .appVersion = "1.2.3",
                .localTime =
                    [] { return std::chrono::local_days{std::chrono::year{2026} / 12 / 24} + std::chrono::hours{20}; },
                .freeSpace = [](const auto&) { return std::uintmax_t{1'000'000'000'000}; }},
            .timer = app.timer,
            .observer = app.observer});
        app.controller.selectTrackInput(gc::audio::InputSource::mono(0));
        sound = std::jthread{[this](const std::stop_token& stop) { play(stop); }};
    }
    ~RealApp()
    {
        sound = {};
        app.controller.stop();
    }
    RealApp(const RealApp&) = delete;
    RealApp& operator=(const RealApp&) = delete;
    RealApp(RealApp&&) = delete;
    RealApp& operator=(RealApp&&) = delete;

    void play(const std::stop_token& stop)
    {
        const auto wall = std::chrono::system_clock::now().time_since_epoch();
        const auto start = gc::video::VideoCapture::steadyNanoseconds();
        const auto wallStart = std::chrono::duration<double>(wall).count();
        for (std::int64_t block = 0; !stop.stop_requested(); ++block) {
            const double seconds = static_cast<double>(block) * blockFrames / rate;
            const auto due = start + static_cast<std::int64_t>(seconds * 1e9);
            while (gc::video::VideoCapture::steadyNanoseconds() < due) {
                std::this_thread::sleep_for(1ms);
            }
            auto input = app.device.input(0);
            for (std::size_t i = 0; i < blockFrames; ++i) {
                const double moment = (wallStart + seconds + (static_cast<double>(i) / rate)) * 1'000.0;
                input[i] =
                    std::fmod(moment, static_cast<double>(periodMs)) < static_cast<double>(flashMs) ? 0.8F : 0.0F;
            }
            app.device.runBlock(blockFrames, due);
        }
    }

    /// Lets the app live, 30 times a second, until `condition` holds.
    bool until(std::chrono::seconds limit, const std::function<bool()>& condition)
    {
        const auto end = std::chrono::steady_clock::now() + limit;
        while (std::chrono::steady_clock::now() < end) {
            app.timer.fire();
            if (condition()) {
                return true;
            }
            std::this_thread::sleep_for(33ms);
        }
        return false;
    }
    void live(std::chrono::seconds time)
    {
        until(time, [] { return false; });
    }

    /// Chooses the phone, opens its page in the browser and starts its camera.
    void connect(gc::test::Browser& browser)
    {
        app.controller.openCameraPicker();
        app.controller.selectCamera(gc::application::phoneCameraId);
        app.controller.chooseCameraMode(app.camera().picker.modes.front());
        REQUIRE(app.camera().status == CameraStatus::WaitingForPhone);
        browser.open(app.camera().phone->address.url);
        REQUIRE(until(10s, [&] { return browser.evaluate("document.readyState") == "complete"; }));
        browser.evaluate("document.getElementById('start').click()");
        const bool connected = until(20s, [&] { return app.camera().status == CameraStatus::Running; });
        INFO(browser.evaluate("document.body.innerText"));
        REQUIRE(connected);
    }

    [[nodiscard]] gc::application::RecordingState recording() const { return app.controller.state().recording; }

    /// Stops, waits for the file and gives its path.
    std::filesystem::path finish()
    {
        app.controller.toggleRecording();
        REQUIRE(until(
            900s, [&] { return recording().transport == TransportState::Stopped && recording().videosToMake == 0; }));
        if (recording().problem) {
            WARN(recording().problem->error.message << " " << recording().problem->error.context);
        }
        REQUIRE(recording().savedTake.has_value());
        return *recording().savedTake / gc::record::take_files::output;
    }
};

std::string utf8(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

template <typename OnFrame>
void decode(const std::filesystem::path& path, AVMediaType type, OnFrame onFrame)
{
    AVFormatContext* input = nullptr;
    REQUIRE(avformat_open_input(&input, utf8(path).c_str(), nullptr, nullptr) == 0);
    REQUIRE(avformat_find_stream_info(input, nullptr) >= 0);
    const int index = av_find_best_stream(input, type, -1, -1, nullptr, 0);
    REQUIRE(index >= 0);
    const AVStream* stream = std::span{input->streams, input->nb_streams}[static_cast<std::size_t>(index)];
    AVCodecContext* context = avcodec_alloc_context3(avcodec_find_decoder(stream->codecpar->codec_id));
    REQUIRE(avcodec_parameters_to_context(context, stream->codecpar) >= 0);
    REQUIRE(avcodec_open2(context, nullptr, nullptr) == 0);
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    const auto drain = [&] {
        while (avcodec_receive_frame(context, frame) == 0) {
            onFrame(static_cast<double>(frame->best_effort_timestamp) * av_q2d(stream->time_base), *frame);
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

struct Result {
    int width{0};
    int height{0};
    int frames{0};
    double videoSeconds{0.0};
    double soundSeconds{0.0};
    std::vector<double> flashes; ///< when each starts
    std::vector<double> bursts;
    std::vector<double> errorsMs; ///< of the flash against its burst: positive when the picture is late
};

Result inspect(const std::filesystem::path& mp4)
{
    Result result;
    bool bright = true; // the first one may have begun before the take
    decode(mp4, AVMEDIA_TYPE_VIDEO, [&](double seconds, const AVFrame& frame) {
        ++result.frames;
        result.width = frame.width;
        result.height = frame.height;
        result.videoSeconds = seconds + (1.0 / 30.0);
        const auto middle = (static_cast<std::size_t>(frame.height) / 2 * static_cast<std::size_t>(frame.linesize[0])) +
            (static_cast<std::size_t>(frame.width) / 2);
        const bool now = std::span{frame.data[0], middle + 1}[middle] > 128;
        if (now && !bright) {
            result.flashes.push_back(seconds);
        }
        bright = now;
    });
    double lastLoud = 0.0;
    decode(mp4, AVMEDIA_TYPE_AUDIO, [&](double seconds, const AVFrame& frame) {
        const std::span planes{frame.extended_data, 1};
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): FFmpeg's planar float audio
        const std::span samples{reinterpret_cast<const float*>(planes[0]), static_cast<std::size_t>(frame.nb_samples)};
        for (std::size_t i = 0; i < samples.size(); ++i) {
            const double moment = seconds + (static_cast<double>(i) / frame.sample_rate);
            result.soundSeconds = moment;
            if (std::abs(samples[i]) > 0.3F) {
                if (moment - lastLoud > 0.5 && moment > 0.25) {
                    result.bursts.push_back(moment);
                }
                lastLoud = moment;
            }
        }
    });
    for (const double flash : result.flashes) {
        for (const double burst : result.bursts) {
            if (std::abs(flash - burst) < 0.5) {
                result.errorsMs.push_back((flash - burst) * 1'000.0);
            }
        }
    }
    std::string errors;
    for (const double error : result.errorsMs) {
        errors += std::format("{:.0f} ", error);
    }
    WARN(std::format("{}x{}, {} frames, video {:.2f} s, sound {:.2f} s, picture late by (ms): {}", result.width,
        result.height, result.frames, result.videoSeconds, result.soundSeconds, errors));
    return result;
}

/// `lostMs`: how much later a flash may look because the frames that showed it were lost.
void checkSync(const Result& result, std::size_t leastFlashes, double lostMs = 0.0)
{
    REQUIRE(result.errorsMs.size() >= leastFlashes);
    double sum = 0.0;
    for (const double error : result.errorsMs) {
        CHECK(std::abs(error) < 67.0 + lostMs); // two frames: drawing, capturing and the video's own grid
        sum += error;
    }
    // Waiting for the next frame alone makes the picture half a frame late.
    CHECK(std::abs(sum / static_cast<double>(result.errorsMs.size())) < 40.0 + lostMs / 2);
}

} // namespace

TEST_CASE("A browser films a take in sync", "[.][browser][phone][sync]")
{
    REQUIRE_FALSE(gc::test::Browser::find().empty());
    const gc::test::TemporaryDirectory profile;
    RealApp real;
    gc::test::Browser browser{profile.path()};
    browser.beforePages(flashingCamera);

    SECTION("at 1080p")
    {
        real.connect(browser);
        CHECK(real.app.camera().phone->compressesVideo);
        real.live(2s);
        real.app.controller.toggleRecording();
        real.live(12s);
        const auto result = inspect(real.finish());
        CHECK(result.width == 1920);
        CHECK(result.height == 1080);
        CHECK(std::abs(result.videoSeconds - result.soundSeconds) < 0.1);
        CHECK(real.recording().droppedVideoFrames < 10); // a busy PC misses a few
        checkSync(result, 7);
        CHECK_FALSE(real.recording().problem.has_value());
    }
    SECTION("with the network cut twice, also when the take ends")
    {
        real.connect(browser);
        real.app.controller.toggleRecording();
        real.live(3s);
        browser.cutNetwork(true);
        real.live(4s);
        browser.cutNetwork(false);
        real.live(3s);
        browser.cutNetwork(true);
        real.live(1s);
        real.app.controller.toggleRecording();
        real.live(4s);
        CHECK(real.recording().transport == TransportState::Stopping);
        CHECK(real.recording().receivingSeconds.has_value());
        browser.cutNetwork(false);
        REQUIRE(real.until(60s, [&] {
            return real.recording().transport == TransportState::Stopped && real.recording().videosToMake == 0;
        }));
        REQUIRE(real.recording().savedTake.has_value());
        const auto result = inspect(*real.recording().savedTake / gc::record::take_files::output);
        CHECK(std::abs(result.videoSeconds - result.soundSeconds) < 0.1);
        checkSync(result, 6);
        CHECK_FALSE(real.recording().problem.has_value());
    }
    SECTION("two takes in a row without reloading the page")
    {
        real.connect(browser);
        for (int take = 0; take < 2; ++take) {
            real.app.controller.toggleRecording();
            real.live(6s);
            checkSync(inspect(real.finish()), 3);
            CHECK_FALSE(real.recording().problem.has_value());
        }
    }
}

TEST_CASE("The best of the camera is what is filmed", "[.][browser][phone][sync][best]")
{
    const gc::test::TemporaryDirectory profile;
    RealApp real;
    gc::test::Browser browser{profile.path()};

    SECTION("at 60 frames per second")
    {
        browser.beforePages(cameraThatGives(1920, 1080, 60));
        real.connect(browser);
        CHECK(real.app.camera().mode->fps.perSecond() == 60.0);
        real.app.controller.toggleRecording();
        real.live(8s);
        const auto result = inspect(real.finish());
        CHECK(result.width == 1920);
        CHECK(std::abs((result.frames / result.videoSeconds) - 60.0) < 1.0);
        checkSync(result, 4);
    }
    SECTION("faster than 60 frames per second: never limited")
    {
        browser.beforePages(cameraThatGives(1280, 720, 120));
        real.connect(browser);
        REQUIRE(real.until(10s, [&] { return real.app.camera().mode->fps.perSecond() == 120.0; }));
        real.app.controller.toggleRecording();
        real.live(8s);
        const auto result = inspect(real.finish());
        CHECK(result.width == 1280);
        WARN("filmed " << result.frames / result.videoSeconds << " fps, lost " << real.recording().droppedVideoFrames);
        CHECK(std::abs((result.frames / result.videoSeconds) - 120.0) < 2.0);
        checkSync(result, 4);
    }
    SECTION("smooth before large: a camera with 4K only at 30 films 1080p at 60")
    {
        browser.beforePages(flashingCamera + "window.cameraFormats = [[3840, 2160, 30], [1920, 1080, 60]];\n");
        real.connect(browser);
        REQUIRE(real.until(10s, [&] { return real.app.camera().mode->fps.perSecond() == 60.0; }));
        CHECK(real.app.camera().mode->width == 1920);
        real.app.controller.toggleRecording();
        real.live(8s);
        const auto result = inspect(real.finish());
        CHECK(result.width == 1920);
        CHECK(std::abs((result.frames / result.videoSeconds) - 60.0) < 1.0);
        checkSync(result, 4);
    }
    SECTION("in 4K, kept however hard it is")
    {
        const int fps = GENERATE(30, 60);
        browser.beforePages(cameraThatGives(3840, 2160, fps));
        real.connect(browser);
        real.live(8s); // nothing is given up in this while
        CHECK(real.app.camera().mode->width == 3840);
        CHECK(real.app.camera().mode->fps.perSecond() == fps);
        real.app.controller.toggleRecording();
        real.live(8s);
        const auto before = std::chrono::steady_clock::now();
        const auto file = real.finish();
        WARN("ready after " << std::chrono::duration<double>(std::chrono::steady_clock::now() - before).count()
                            << " s, lost " << real.recording().droppedVideoFrames);
        const auto result = inspect(file);
        CHECK(result.width == static_cast<int>(real.app.camera().mode->width));
        checkSync(result, 4);
    }
    SECTION("even when the phone cannot compress every frame: the loss is told, not the size cut")
    {
        browser.beforePages(cameraThatGives(3840, 2160, 30) + slowEncoder);
        real.connect(browser);
        real.live(10s);
        CHECK(real.app.camera().mode->width == 3840);
        real.app.controller.toggleRecording();
        real.live(6s);
        const auto result = inspect(real.finish());
        CHECK(result.width == 3840);
        CHECK(real.recording().droppedVideoFrames > 0);
        CHECK(real.app.camera().phone->compressesVideo);
        checkSync(result, 3, 67.0); // half the frames are lost: up to two in a row
    }
    SECTION("but not more than the browser accepts")
    {
        browser.beforePages(cameraThatGives(3840, 2160, 60) +
            "const asked = VideoEncoder.isConfigSupported; VideoEncoder.isConfigSupported = (config) => "
            "config.width > 1920 ? Promise.resolve({ supported: false }) : asked.call(VideoEncoder, config);");
        real.connect(browser);
        CHECK(real.app.camera().mode->width == 1920);
        CHECK(real.app.camera().mode->fps.perSecond() == 60.0);
        CHECK(real.app.camera().phone->compressesVideo);
    }
    SECTION("with less quality, and every frame, when the network is slow")
    {
        browser.beforePages(flashingCamera);
        real.connect(browser);
        real.app.controller.toggleRecording();
        real.live(3s);
        browser.evaluate("(queuedBytes += 70e6, easeNetwork(), queuedBytes -= 70e6)");
        CHECK(browser.evaluate("share < 1") == "true");
        real.live(12s);
        CHECK(browser.evaluate("share") == "1"); // and back once the network recovers
        const auto result = inspect(real.finish());
        CHECK(real.recording().droppedVideoFrames < 10); // a busy PC misses a few
        CHECK_FALSE(real.recording().problem.has_value());
        checkSync(result, 4);
    }
}

TEST_CASE("A browser that cannot compress video films with images", "[.][browser][phone][sync]")
{
    const gc::test::TemporaryDirectory profile;
    RealApp real;
    gc::test::Browser browser{profile.path()};
    browser.beforePages(flashingCamera + "\ndelete window.VideoEncoder;");
    real.connect(browser);
    CHECK_FALSE(real.app.camera().phone->compressesVideo);
    real.app.controller.toggleRecording();
    real.live(8s);
    const auto result = inspect(real.finish());
    CHECK(result.width == 1280);
    checkSync(result, 4);
}

TEST_CASE("A browser films a take held upright", "[.][browser][phone][sync]")
{
    const gc::test::TemporaryDirectory profile;
    RealApp real;
    gc::test::Browser browser{profile.path()};
    browser.beforePages(flashingCamera + "window.heldUpright = true;");
    real.connect(browser);
    CHECK(real.app.camera().phone->compressesVideo);
    real.app.controller.toggleRecording();
    real.live(6s);
    const auto result = inspect(real.finish());
    CHECK(result.width == 1080);
    CHECK(result.height == 1920);
    checkSync(result, 3);
}

TEST_CASE("A browser that ignores the format asked for still films in H.264", "[.][browser][phone][sync]")
{
    const gc::test::TemporaryDirectory profile;
    RealApp real;
    gc::test::Browser browser{profile.path()};
    browser.beforePages(flashingCamera + stubbornEncoder);
    real.connect(browser);
    real.app.controller.toggleRecording();
    real.live(6s);
    const auto result = inspect(real.finish());
    CHECK(real.app.camera().phone->compressesVideo);
    checkSync(result, 3);
    CHECK_FALSE(real.recording().problem.has_value());
}

TEST_CASE("A phone locked during a take comes back in sync", "[.][browser][phone][sync]")
{
    const gc::test::TemporaryDirectory profile;
    RealApp real;
    gc::test::Browser browser{profile.path()};
    browser.beforePages(flashingCamera + sleepyPhone + fragileEncoder);
    real.connect(browser);
    real.app.controller.toggleRecording();
    const auto encoders = browser.evaluate("window.encoders + 1");
    real.live(5s);
    browser.evaluate("void setTimeout(() => { loseEncoder(); sleepFor(8000); }, 0)");
    real.live(16s);
    CHECK(real.recording().transport == TransportState::Recording);
    CHECK(browser.evaluate("window.encoders") == encoders);
    const auto result = inspect(real.finish());
    CHECK(real.app.camera().phone->compressesVideo);
    CHECK(std::abs(result.videoSeconds - result.soundSeconds) < 0.1);
    CHECK_FALSE(real.recording().problem.has_value());
    // The picture stands still meanwhile, so a flash may end with the sleep: the last ones tell.
    REQUIRE(result.errorsMs.size() >= 7);
    for (const double error : std::span{result.errorsMs}.last(4)) {
        CHECK(std::abs(error) < 67.0);
    }
}

TEST_CASE("A camera that another app takes away is opened again", "[.][browser][phone]")
{
    const gc::test::TemporaryDirectory profile;
    RealApp real;
    gc::test::Browser browser{profile.path()};
    browser.beforePages(flashingCamera);
    real.connect(browser);
    browser.evaluate("stream.getTracks().forEach((track) => track.stop())");
    const auto shown = [&] { return browser.evaluate("document.getElementById('state').textContent"); };
    CHECK(real.until(6s, [&] { return shown() == "The camera has stopped"; }));
    CHECK(real.until(6s, [&] { return shown() == "Connected to GuitarCam"; }));
    CHECK(browser.evaluate("stream.getVideoTracks()[0].readyState") == "live");
}

TEST_CASE("A browser that refuses the camera leads to the certificate", "[.][browser][phone]")
{
    const gc::test::TemporaryDirectory profile;
    RealApp real;
    gc::test::Browser browser{profile.path()};
    browser.beforePages(
        "navigator.mediaDevices.getUserMedia = async () => { throw new DOMException('no', 'NotAllowedError'); };");
    real.app.controller.openCameraPicker();
    real.app.controller.selectCamera(gc::application::phoneCameraId);
    real.app.controller.chooseCameraMode(real.app.camera().picker.modes.front());
    browser.open(real.app.camera().phone->address.url);
    REQUIRE(real.until(10s, [&] { return browser.evaluate("document.readyState") == "complete"; }));
    browser.evaluate("document.getElementById('start').click()");
    REQUIRE(real.until(5s, [&] { return browser.evaluate("document.getElementById('refused').hidden") == "false"; }));
    browser.evaluate("document.getElementById('refused').click()");
    CHECK(browser.evaluate("document.getElementById('help').hidden") == "false");
    CHECK(browser.evaluate("fetch(document.getElementById('certificate').href).then((a) => a.status)") == "200");
}

TEST_CASE("The page offers to get rid of the browser's warning", "[.][browser][phone]")
{
    const gc::test::TemporaryDirectory profile;
    RealApp real;
    gc::test::Browser browser{profile.path()};
    real.connect(browser); // an ordinary page that works
    browser.open(real.app.camera().phone->address.url);
    REQUIRE(real.until(10s, [&] { return browser.evaluate("document.readyState") == "complete"; }));
    browser.evaluate("document.getElementById('trust').click()");
    CHECK(browser.evaluate("document.getElementById('help').hidden") == "false");
    CHECK(browser.evaluate("document.getElementById('helpTitle').textContent") == "Open this page without a warning");
    browser.evaluate("document.getElementById('back').click()");
    CHECK(browser.evaluate("document.getElementById('welcome').hidden") == "false");
}

TEST_CASE("Closing the page in a take keeps the sound and says so", "[.][browser][phone]")
{
    const gc::test::TemporaryDirectory profile;
    RealApp real;
    gc::test::Browser browser{profile.path()}; // the browser's own pretend camera
    real.connect(browser);
    real.app.controller.toggleRecording();
    real.live(4s);
    browser.open("about:blank");
    real.live(3s);
    CHECK(real.recording().transport == TransportState::Recording);
    const auto before = std::chrono::steady_clock::now();
    const auto result = inspect(real.finish());
    CHECK(std::chrono::steady_clock::now() - before < 40s);
    CHECK(result.soundSeconds > 6.5);
    CHECK(std::abs(result.videoSeconds - result.soundSeconds) < 0.1);
    REQUIRE(real.recording().problem.has_value());
    CHECK(real.recording().problem->kind == gc::application::RecordingProblem::Kind::VideoCutShort);
}

TEST_CASE("How late the picture is, with a webcam and with a phone", "[.][measure]")
{
    struct Filmed {
        int width;
        int height;
        int fps;
        bool phone;
    };
    const auto filmed = GENERATE(Filmed{1280, 720, 30, false}, Filmed{1920, 1080, 30, false},
        Filmed{1920, 1080, 60, false}, Filmed{1920, 1080, 30, true}, Filmed{1920, 1080, 60, true},
        Filmed{3840, 2160, 30, true}, Filmed{3840, 2160, 60, true});
    const bool busy = GENERATE(false, true);

    const gc::test::TemporaryDirectory profile;
    RealApp real;
    std::optional<gc::test::Browser> browser;
    if (filmed.phone) {
        browser.emplace(profile.path());
        browser->beforePages(cameraThatGives(filmed.width, filmed.height, filmed.fps));
        real.connect(*browser);
    } else {
        const gc::video::CameraMode mode{.width = static_cast<std::uint32_t>(filmed.width),
            .height = static_cast<std::uint32_t>(filmed.height),
            .fps = {.numerator = static_cast<std::uint32_t>(filmed.fps), .denominator = 1},
            .format = gc::video::PixelFormat::Mjpeg,
            .formatName = "MJPG"};
        real.app.cameras.setDevices({{.id = "webcam", .name = "Webcam", .modes = {mode}}});
        real.app.controller.openCameraPicker();
        real.app.controller.selectCamera("webcam");
        real.app.controller.chooseCameraMode(mode);
        REQUIRE(real.until(10s, [&] { return real.app.camera().status == CameraStatus::Running; }));
    }
    real.live(3s);
    Result result;
    std::uint64_t lost = 0;
    {
        std::vector<std::jthread> load; // every core of this PC at work, as with heavy plugins and other programs
        for (unsigned i = 0; busy && i < std::thread::hardware_concurrency(); ++i) {
            load.emplace_back([](const std::stop_token& stop) {
                while (!stop.stop_requested()) {
                }
            });
        }
        real.app.controller.toggleRecording();
        real.live(45s);
        real.app.controller.toggleRecording();
        REQUIRE(real.until(900s, [&] { return real.recording().transport != TransportState::Recording; }));
        load.clear();
    }
    REQUIRE(real.until(900s,
        [&] { return real.recording().transport == TransportState::Stopped && real.recording().videosToMake == 0; }));
    REQUIRE(real.recording().savedTake.has_value());
    lost = real.recording().droppedVideoFrames;
    result = inspect(*real.recording().savedTake / gc::record::take_files::output);

    auto& errors = result.errorsMs;
    REQUIRE(errors.size() >= 25);
    std::ranges::sort(errors);
    double sum = 0.0;
    for (const double error : errors) {
        sum += error;
    }
    const double mean = sum / static_cast<double>(errors.size());
    WARN(std::format(
        "RESULT {} {}x{} at {}, {}: mean {:.0f} ms, from {:.0f} to {:.0f}, 95 % under {:.0f}; lost {} of {}",
        filmed.phone ? "phone" : "webcam", result.width, result.height, filmed.fps, busy ? "busy PC" : "quiet PC", mean,
        errors.front(), errors.back(), errors[errors.size() * 95 / 100], lost, result.frames));
    CHECK(mean < (busy ? 60.0 : 40.0));
}

TEST_CASE("Five minutes arrive whole and stay in sync", "[.][long]")
{
    const gc::test::TemporaryDirectory profile;
    RealApp real;
    gc::test::Browser browser{profile.path()};
    browser.beforePages(GENERATE(as<std::string>{}, flashingCamera, cameraThatGives(3840, 2160, 60)));
    real.connect(browser);
    real.live(15s); // the page finds out what this PC can compress
    WARN("filmed in " << real.app.camera().mode->width << " at " << real.app.camera().mode->fps.perSecond());
    real.app.controller.toggleRecording();
    real.live(300s);
    const auto result = inspect(real.finish());
    WARN("lost " << real.recording().droppedVideoFrames);
    CHECK(static_cast<double>(real.recording().droppedVideoFrames) < 0.1 * result.frames);
    CHECK(std::abs(result.videoSeconds - result.soundSeconds) < 0.1);
    checkSync(result, 200);
}
