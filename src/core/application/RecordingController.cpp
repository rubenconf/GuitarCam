// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/RecordingController.h"

#include "core/application/SessionMapping.h"
#include "core/base/RecordingTap.h"
#include "core/base/VideoTap.h"
#include "core/record/FinalizePlan.h"
#include "core/record/StemWriter.h"
#include "core/record/TakeFolder.h"
#include "core/record/VideoRecorder.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <system_error>
#include <utility>

namespace gc::application {

namespace {

/// How long a writer may fall behind (a busy disk) before frames are dropped.
constexpr double audioBufferSeconds = 5.0;
/// One clock point per audio block; enough for `audioBufferSeconds` of the smallest usual blocks (32 frames at 96 kHz).
constexpr std::size_t clockPoints = 16'384;
/// The free space is read about once a second.
constexpr int spaceCheckTicks = 30;
/// A lost frame is filled by holding the one before a frame longer, which nobody sees; one in a hundred lost makes the
/// picture jerky. Counted over at least `lossSeconds`, so that one frame lost early in a take is not one in a hundred.
constexpr double noticeableVideoLoss = 0.01;
constexpr double lossSeconds = 10.0;

record::VideoFormat videoFormat(const video::CameraMode& mode)
{
    const auto coding = [&] {
        switch (mode.format) {
        case video::PixelFormat::Yuyv422: return record::VideoCoding::Yuyv422;
        case video::PixelFormat::Nv12: return record::VideoCoding::Nv12;
        case video::PixelFormat::H264: return record::VideoCoding::H264;
        default: return record::VideoCoding::Mjpeg;
        }
    }();
    return {.width = mode.width,
        .height = mode.height,
        .fpsNumerator = mode.fps.numerator,
        .fpsDenominator = mode.fps.denominator,
        .coding = coding};
}

} // namespace

/// A take from Record until its files are complete. The writers are declared after what they read and write.
struct RecordingController::Take {
    Take(std::filesystem::path takeFolder, record::TakeMetadata takeMetadata, std::size_t videoFrames)
        : folder(std::move(takeFolder))
        , metadata(std::move(takeMetadata))
        , audioTap(metadata.sampleRate, audioBufferSeconds, clockPoints, backingStart(metadata))
        , videoTap(videoFrames)
    {}

    [[nodiscard]] static std::optional<std::int64_t> backingStart(const record::TakeMetadata& metadata)
    {
        return metadata.backing.transform([&metadata](const record::TakeBacking& backing) {
            return static_cast<std::int64_t>(std::llround(backing.startSeconds * metadata.sampleRate));
        });
    }
    [[nodiscard]] double seconds() const
    {
        return stems ? static_cast<double>(stems->framesWritten()) / metadata.sampleRate : 0.0;
    }
    [[nodiscard]] std::uint64_t droppedAudio() const
    {
        return std::max({audioTap.droppedDry.load(std::memory_order_relaxed),
            audioTap.droppedProcessed.load(std::memory_order_relaxed),
            audioTap.backing ? audioTap.backing->dropped.load(std::memory_order_relaxed) : 0});
    }
    [[nodiscard]] std::uint64_t droppedVideo() const { return videoTap.dropped.load(std::memory_order_relaxed); }
    [[nodiscard]] bool videoLossNoticeable() const
    {
        if (!metadata.camera) {
            return false;
        }
        const auto& format = metadata.camera->format;
        const double frames = std::max(seconds(), lossSeconds) * format.fpsNumerator / format.fpsDenominator;
        return static_cast<double>(droppedVideo()) > noticeableVideoLoss * frames;
    }
    [[nodiscard]] double bytesPerSecond() const
    {
        const int stemChannels = metadata.dryChannels + 2 + (metadata.backing ? 2 : 0);
        return record::takeBytesPerSecond(
            metadata.sampleRate, stemChannels, metadata.camera ? std::optional{metadata.camera->format} : std::nullopt);
    }

    std::filesystem::path folder;
    record::TakeMetadata metadata;
    RecordingTap audioTap;
    VideoTap videoTap;
    std::unique_ptr<record::StemWriter> stems;
    std::unique_ptr<record::VideoRecorder> video; ///< none without a camera
};

RecordingController::RecordingController(RecordingServices services, audio::AudioEngine& engine,
    CameraController& camera, StoredDocument<session::Settings>& settings, Log& log)
    : services_(std::move(services))
    , engine_(engine)
    , camera_(camera)
    , settings_(settings)
    , log_(log)
{}

// NOLINTNEXTLINE(bugprone-exception-escape): locking a mutex throws only when it is misused
RecordingController::~RecordingController()
{
    if (!take_) {
        return; // a finalize still running is cancelled by its job: that take and those waiting stay Recorded
    }
    if (recording()) {
        log_.info("Quit while recording: the take is kept to be finalized at the next start");
        disconnect();
    }
    completeFiles();
}

std::filesystem::path RecordingController::takesFolder() const
{
    const auto& chosen = settings_.value().recording.takesFolder;
    return chosen.empty() ? services_.defaultTakesFolder : pathFromText(chosen);
}

void RecordingController::findUnfinished()
{
    unfinished_ = record::findUnfinishedTakes(takesFolder(), services_.metadata);
    for (const auto& take : unfinished_) {
        log_.info("Unfinished take found: {}", toText(take.folder));
    }
}

void RecordingController::start(const TakeSetup& setup)
{
    if (!transport_.canRecord()) {
        return;
    }
    problem_.reset();
    savedTake_.reset();
    if (auto begun = begin(setup); !begun) {
        log_.error("The take did not start ({}: {} {})", toString(begun.error().code), begun.error().message,
            begun.error().context);
        problem_ = {.kind = RecordingProblem::Kind::NotStarted, .error = std::move(begun.error())};
    }
}

Expected<void> RecordingController::begin(const TakeSetup& setup)
{
    const auto startedAt = services_.localTime();
    record::TakeMetadata metadata{.appVersion = services_.appVersion,
        .startedAt = std::format("{:%FT%T}", startedAt),
        .state = record::TakeState::Recording,
        .audioDevice = setup.device.driver + ": " + setup.device.device,
        .sampleRate = setup.device.sampleRate,
        .bufferFrames = static_cast<std::uint32_t>(setup.device.bufferFrames),
        .input = setup.input,
        .dryChannels = setup.dryChannels,
        .latencies = {.output = static_cast<std::int64_t>(setup.device.outputLatencyFrames),
            .input = static_cast<std::int64_t>(setup.device.inputLatencyFrames),
            .chain = static_cast<std::int64_t>(setup.chainLatencyFrames)},
        .offsets = {.instrumentMs = settings_.value().recording.instrumentOffsetMs, .cameraMs = 0.0},
        .plugins = setup.plugins,
        .backing = setup.backing,
        .camera = std::nullopt,
        .audioFrames = 0,
        .audioFramesDropped = 0,
        .duplicatedFrames = 0,
        .droppedFramesCfr = 0,
        .problem = {}};
    std::size_t videoFrames = 1; // none without a camera
    const auto& camera = camera_.state();
    if (camera.status == CameraStatus::Running && camera.mode) {
        metadata.camera = record::TakeCamera{.name = camera.deviceName,
            .format = videoFormat(*camera.mode),
            .firstPosition = std::nullopt,
            .framesWritten = 0,
            .framesBeforeStart = 0,
            .framesDropped = 0};
        metadata.offsets.cameraMs = state().cameraOffsetMs;
        videoFrames = camera_.tapFrames();
    }

    auto folder = record::createTakeFolder(takesFolder(), record::takeFolderName(startedAt));
    if (!folder) {
        return std::unexpected(std::move(folder.error()));
    }
    auto take = std::make_unique<Take>(*folder, std::move(metadata), videoFrames);
    auto ready = checkSpace(take->folder, take->bytesPerSecond());
    if (ready) {
        ready = openWriters(*take);
    }
    if (!ready) {
        take.reset(); // closes the files before their folder goes
        std::error_code ignored;
        std::filesystem::remove_all(*folder, ignored);
        return ready;
    }

    droppedAudio_ = 0;
    droppedVideo_ = 0;
    videoLossSeen_ = false;
    peakCpuLoad_ = 0.0;
    xrunsAtStart_.reset();
    xruns_ = 0;
    spaceTicks_ = 0;
    take_ = std::move(take);
    transport_.handle(audio::TransportEvent::Record);
    services_.power.keepAwake(true);
    if (take_->video) {
        camera_.startRecording(take_->videoTap); // before the audio: frames from before its first sample are left out
    }
    engine_.startRecording(take_->audioTap);
    log_.info("Recording into {}", toText(take_->folder));
    return {};
}

Expected<void> RecordingController::checkSpace(const std::filesystem::path& folder, double bytesPerSecond) const
{
    const auto available = services_.freeSpace(folder);
    if (available && record::judgeSpace(*available, bytesPerSecond) != record::SpaceVerdict::Enough) {
        return std::unexpected(Error{.code = ErrorCode::ResourceExhausted,
            .message = "Not enough free disk space for a take",
            .context = toText(folder)});
    }
    return {};
}

Expected<void> RecordingController::openWriters(Take& take)
{
    auto& metadata = take.metadata;
    if (auto saved = services_.metadata.save(take.folder, metadata); !saved) {
        return saved;
    }
    std::vector<record::Stem> stems;
    const auto addStem = [&](const char* name, rigtorp::SPSCQueue<StereoFrame>& queue, int channels) {
        auto file = services_.audioFiles.createWav(take.folder / name, metadata.sampleRate, channels);
        if (file) {
            stems.push_back({.queue = queue, .file = std::move(*file), .channels = channels});
        }
        return file.transform([](const auto&) {});
    };
    auto created = addStem(record::take_files::dryStem, take.audioTap.dry, metadata.dryChannels);
    if (created) {
        created = addStem(record::take_files::processedStem, take.audioTap.processed, 2);
    }
    if (created && take.audioTap.backing) {
        created = addStem(record::take_files::backingStem, take.audioTap.backing->queue, 2);
    }
    if (!created) {
        return created;
    }
    if (metadata.camera) {
        auto opened = services_.videoSink.open(
            take.folder / record::take_files::video, metadata.camera->format, metadata.sampleRate);
        if (!opened) {
            return opened;
        }
        take.video = std::make_unique<record::VideoRecorder>(
            take.audioTap, take.videoTap, services_.videoSink, metadata.sampleRate, metadata.camera->format.coding);
    }
    take.stems = std::make_unique<record::StemWriter>(std::move(stems));
    return {};
}

void RecordingController::stop()
{
    if (transport_.handle(audio::TransportEvent::Stop)) {
        disconnect();
    }
}

void RecordingController::audioInterrupted(const std::string& why)
{
    endEarly(audio::TransportEvent::DeviceLost,
        {.code = ErrorCode::Unavailable, .message = "The audio device stopped", .context = why});
}

void RecordingController::endEarly(audio::TransportEvent event, Error why)
{
    if (!transport_.handle(event)) {
        return; // no take is being recorded
    }
    log_.warn("The take ends early ({}: {} {})", toString(why.code), why.message, why.context);
    take_->metadata.problem = why.message;
    problem_ = {.kind = event == audio::TransportEvent::DeviceLost ? RecordingProblem::Kind::AudioStopped
                                                                   : RecordingProblem::Kind::EndedEarly,
        .error = std::move(why)};
    disconnect();
}

void RecordingController::disconnect()
{
    engine_.stopRecording();
    engine_.stopBacking(); // after the take: its fade out is not recorded
    camera_.stopRecording();
    services_.power.keepAwake(false);
}

void RecordingController::poll(const audio::DeviceTelemetry& load)
{
    if (recording()) {
        peakCpuLoad_ = std::max(peakCpuLoad_, load.cpuLoad);
        xrunsAtStart_ = xrunsAtStart_.value_or(load.xruns);
        xruns_ = std::max(xruns_, load.xruns - *xrunsAtStart_); // a lost device reports -1: what was counted stays
        watch();
    } else if (take_ && waitingForVideo()) {
        countLosses(*take_);
    } else if (take_ && engine_.recordingReleased()) {
        endTake();
    }
    if (job_ && job_->done()) {
        finalizeEnded();
    }
    if (!job_ && !toFinalize_.empty()) {
        finalizeNext();
    }
}

void RecordingController::endTake()
{
    completeFiles();
    auto take = std::move(take_);
    transport_.handle(audio::TransportEvent::FilesComplete);
    if (take->metadata.audioFrames == 0) {
        // Stopped before the first audio block: there is nothing to keep.
        std::error_code ignored;
        std::filesystem::remove_all(take->folder, ignored);
        if (!problem_) {
            problem_ = {.kind = RecordingProblem::Kind::Empty,
                .error = {.code = ErrorCode::FailedPrecondition, .message = "Nothing was recorded", .context = {}}};
        }
        return;
    }
    toFinalize_.push_back({.folder = std::move(take->folder), .metadata = std::move(take->metadata)});
}

void RecordingController::countLosses(const Take& take)
{
    droppedAudio_ = take.droppedAudio();
    droppedVideo_ = take.droppedVideo();
    videoLossSeen_ = videoLossSeen_ || take.videoLossNoticeable(); // once seen, it stays for the take
}

void RecordingController::watch()
{
    countLosses(*take_);
    if (take_->stems->failed()) {
        endEarly(audio::TransportEvent::Stop, take_->stems->error().value_or(Error{}));
        return;
    }
    if (auto& camera = take_->metadata.camera; camera && take_->video) {
        if (take_->video->failed()) {
            endEarly(audio::TransportEvent::Stop, take_->video->error().value_or(Error{}));
            return;
        }
        // Finalize cannot place the video without this, so it must survive a crash of the app.
        if (!camera->firstPosition) {
            camera->firstPosition = take_->video->stats().firstPosition;
            if (camera->firstPosition) {
                save(take_->folder, take_->metadata);
            }
        }
    }
    watchSpace();
}

void RecordingController::watchSpace()
{
    if (spaceTicks_++ % spaceCheckTicks != 0) {
        return;
    }
    const auto available = services_.freeSpace(take_->folder);
    if (!available) {
        return;
    }
    const double rate = take_->bytesPerSecond();
    if (record::judgeSpace(*available, rate) == record::SpaceVerdict::StopNow) {
        endEarly(audio::TransportEvent::Stop,
            {.code = ErrorCode::ResourceExhausted,
                .message = "The disk is almost full",
                .context = toText(take_->folder)});
    }
}

bool RecordingController::waitingForVideo() const
{
    return take_ && !recording() && take_->video && !take_->video->failed() && camera_.receiving();
}

void RecordingController::completeFiles()
{
    const bool endMissing = camera_.endMissing();
    camera_.releaseRecording();
    auto& take = *take_;
    take.stems->finish();
    if (auto& camera = take.metadata.camera; camera && take.video) {
        take.video->finish();
        const auto stats = take.video->stats();
        camera->firstPosition = stats.firstPosition;
        camera->framesWritten = stats.written;
        camera->framesBeforeStart = stats.beforeStart;
        camera->framesDropped = take.droppedVideo();
    }
    countLosses(take);
    take.metadata.audioFrames = take.stems->framesWritten();
    take.metadata.audioFramesDropped = droppedAudio_;
    if (auto error = take.stems->error(); error && !problem_) { // the last write, after Stop
        take.metadata.problem = error->message;
        problem_ = {.kind = RecordingProblem::Kind::EndedEarly, .error = std::move(*error)};
    }
    if (endMissing && !problem_) {
        take.metadata.problem = "The phone went away during the take";
        problem_ = {.kind = RecordingProblem::Kind::VideoCutShort,
            .error = {.code = ErrorCode::Unavailable, .message = take.metadata.problem, .context = {}}};
    }
    take.metadata.state = record::TakeState::Recorded;
    save(take.folder, take.metadata);
    log_.info(
        "Take recorded: {:.1f} s, {} audio frames and {} video frames dropped, {} dropouts, audio load up to {:.0f} %",
        take.seconds(), droppedAudio_, droppedVideo_, xruns_, peakCpuLoad_ * 100.0);
}

void RecordingController::finalizeNext()
{
    finalizing_ = std::move(toFinalize_.front());
    toFinalize_.pop_front();
    const auto& [folder, metadata] = finalizing_;
    auto plan = record::planFinalize(record::finalizeRequest(folder, metadata));
    const double seconds = static_cast<double>(metadata.audioFrames) / metadata.sampleRate;
    job_ = std::make_unique<record::FinalizeJob>(services_.finalizer, plan.value_or(record::FinalizePlan{}), seconds);
}

void RecordingController::finalizeEnded()
{
    auto result = job_->result().value_or(std::unexpected(Error{}));
    job_.reset();
    auto [folder, metadata] = std::exchange(finalizing_, {});
    if (result) {
        metadata.state = record::TakeState::Finalized;
        metadata.duplicatedFrames = result->duplicatedFrames;
        metadata.droppedFramesCfr = result->droppedFrames;
        save(folder, metadata);
        if (auto removed = record::removeIntermediates(folder); !removed) {
            log_.warn("{} ({})", removed.error().message, removed.error().context);
        }
        log_.info("Take finalized: {} ({} frames repeated, {} left out)", toText(folder), result->duplicatedFrames,
            result->droppedFrames);
        savedTake_ = std::move(folder);
        return;
    }

    auto error = std::move(result.error());
    std::error_code ignored;
    std::filesystem::remove(folder / record::take_files::output, ignored); // a partial file would look like the take
    if (error.code == ErrorCode::Cancelled) {
        log_.info("Finalize cancelled: {}", toText(folder));
        return; // still Recorded: offered at the next start
    }
    log_.error("Finalize failed: {} ({}): {}", toText(folder), error.message, error.context);
    if (error.code != ErrorCode::NotFound) { // without ffmpeg the take is fine: offered again at the next start
        metadata.state = record::TakeState::Failed;
        metadata.problem = error.message;
        save(folder, metadata);
    }
    problem_ = {.kind = RecordingProblem::Kind::NotFinalized, .error = std::move(error)};
}
void RecordingController::save(const std::filesystem::path& folder, const record::TakeMetadata& metadata)
{
    if (auto saved = services_.metadata.save(folder, metadata); !saved) {
        log_.warn("{} ({})", saved.error().message, saved.error().context);
    }
}

void RecordingController::cancelFinalize()
{
    if (waitingForVideo()) {
        log_.info("The take is completed with the video that has arrived");
        camera_.releaseRecording();
        return;
    }
    if (job_) {
        job_->cancel();
    }
    for (const auto& take : toFinalize_) {
        log_.info("Left for the next start: {}", toText(take.folder)); // still Recorded
    }
    toFinalize_.clear();
}

void RecordingController::finalizeUnfinished()
{
    if (unfinished_.empty()) {
        return;
    }
    problem_.reset();
    log_.info("Finalizing the unfinished take {}", toText(unfinished_.front().folder));
    toFinalize_.push_back(std::move(unfinished_.front()));
    unfinished_.erase(unfinished_.begin());
}

void RecordingController::keepUnfinished()
{
    if (unfinished_.empty()) {
        return;
    }
    auto [folder, metadata] = std::move(unfinished_.front());
    unfinished_.erase(unfinished_.begin());
    metadata.state = record::TakeState::Failed;
    metadata.problem = "Left without a final file by the player";
    save(folder, metadata);
}

RecordingState RecordingController::state() const
{
    const auto& settings = settings_.value();
    return {.transport = transport_.state(),
        .elapsedSeconds = recording() && take_ ? take_->seconds() : 0.0,
        .droppedAudioFrames = droppedAudio_,
        .droppedVideoFrames = videoLossSeen_ ? droppedVideo_ : 0,
        .receivingSeconds = waitingForVideo() ? std::optional{camera_.secondsToReceive()} : std::nullopt,
        .finalizeProgress = job_ ? job_->progress() : 0.0,
        .videosToMake = toFinalize_.size() + (job_ ? 1U : 0U),
        .savedTake = savedTake_,
        .problem = problem_,
        .unfinishedTake = unfinished_.empty() ? std::nullopt : std::optional{unfinished_.front().folder},
        .takesFolder = takesFolder(),
        .instrumentOffsetMs = settings.recording.instrumentOffsetMs,
        .cameraOffsetMs = settings.camera ? settings.recording.cameraOffsetMs(settings.camera->id) : 0.0,
        .countdownSeconds = settings.recording.countdownSeconds,
        .countdownLeft = std::nullopt};
}

} // namespace gc::application
