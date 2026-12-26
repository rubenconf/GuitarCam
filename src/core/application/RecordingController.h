// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"
#include "core/application/CameraController.h"
#include "core/application/StoredDocument.h"
#include "core/application/ports/PowerGuard.h"
#include "core/audio/AudioEngine.h"
#include "core/audio/Transport.h"
#include "core/audio/ports/AudioDevice.h"
#include "core/base/Error.h"
#include "core/base/Log.h"
#include "core/record/FinalizeJob.h"
#include "core/record/TakeMetadata.h"
#include "core/record/TakeRecovery.h"
#include "core/record/ports/AudioFileWriter.h"
#include "core/record/ports/MediaFinalizer.h"
#include "core/record/ports/TakeMetadataStore.h"
#include "core/record/ports/VideoSink.h"
#include "core/session/Settings.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gc::application {

/// What recording works with, from the composition root.
struct RecordingServices {
    record::AudioFileWriters& audioFiles;
    record::VideoSink& videoSink;
    record::MediaFinalizer& finalizer;
    record::TakeMetadataStore& metadata;
    PowerGuard& power;
    std::filesystem::path defaultTakesFolder;
    std::string appVersion;
    std::function<std::chrono::local_seconds()> localTime;
    /// Bytes free on the disk of an existing folder; nothing when the system does not say.
    std::function<std::optional<std::uintmax_t>(const std::filesystem::path&)> freeSpace;
};

/// What the rest of the application knows about a take when it starts.
struct TakeSetup {
    audio::DeviceSetup device;
    std::string input;
    int dryChannels{1};
    std::size_t chainLatencyFrames{0};
    std::vector<std::string> plugins;
    std::optional<record::TakeBacking> backing; ///< the song to play it over, already in the engine
};

/// Records takes: drives the transport, connects the engine and the camera to the take's writer threads,
/// watches the take while it records, and turns it into its final file in the background, one take after another, so
/// the next take can start as soon as the files of the last one are complete. Whatever goes wrong, what was recorded
/// stays in the take folder. Main thread only.
class RecordingController final {
public:
    RecordingController(RecordingServices services, audio::AudioEngine& engine, CameraController& camera,
        StoredDocument<session::Settings>& settings, Log& log);
    RecordingController(const RecordingController&) = delete;
    RecordingController& operator=(const RecordingController&) = delete;
    RecordingController(RecordingController&&) = delete;
    RecordingController& operator=(RecordingController&&) = delete;
    /// Completes the files of a take still being recorded (the next start offers to finalize it). The audio device
    /// must be closed, so the engine has let go of the take.
    ~RecordingController();

    /// Looks for takes an earlier run left unfinished.
    void findUnfinished();

    void start(const TakeSetup& setup);
    void stop();
    /// The audio device stopped or changed: a take being recorded ends with what it has.
    void audioInterrupted(const std::string& why);
    /// Follows the take (30 Hz refresh): its health while recording, then its files; and the final videos still to
    /// make. `load` is the audio device's now: a take's highest goes to the log, where a tester's report needs it.
    void poll(const audio::DeviceTelemetry& load);

    /// While a phone still sends the take's video, stops waiting for it. Otherwise stops making final videos: the takes
    /// waiting for theirs keep their files and are offered at the next start.
    void cancelFinalize();
    void dismissProblem() { problem_.reset(); }
    /// Puts the first unfinished take of an earlier run in line for its final video.
    void finalizeUnfinished();
    void keepUnfinished();

    /// A take can start: none is being recorded, and the files of the last one are complete.
    [[nodiscard]] bool canStart() const noexcept { return transport_.canRecord(); }
    [[nodiscard]] bool recording() const noexcept { return !transport_.structuralChangesAllowed(); }
    [[nodiscard]] RecordingState state() const;

private:
    struct Take;

    [[nodiscard]] std::filesystem::path takesFolder() const;
    Expected<void> begin(const TakeSetup& setup);
    /// Creates the take's files and writer threads in its folder, already created.
    Expected<void> openWriters(Take& take);
    [[nodiscard]] Expected<void> checkSpace(const std::filesystem::path& folder, double bytesPerSecond) const;
    void countLosses(const Take& take);
    void watch();
    void watchSpace();
    /// The take is over, but a phone still owes some of its video.
    [[nodiscard]] bool waitingForVideo() const;
    /// Ends the take for `why`, which is shown to the player.
    void endEarly(audio::TransportEvent event, Error why);
    /// The engine and the camera send nothing more to the take.
    void disconnect();
    /// Once the engine has let go of the take: completes its files.
    void completeFiles();
    /// The take is over and its files complete: it goes in line for its final video.
    void endTake();
    void finalizeNext();
    void finalizeEnded();
    void save(const std::filesystem::path& folder, const record::TakeMetadata& metadata);

    RecordingServices services_;
    audio::AudioEngine& engine_;
    CameraController& camera_;
    StoredDocument<session::Settings>& settings_;
    Log& log_;

    audio::Transport transport_;
    std::unique_ptr<Take> take_; ///< from Record until its files are complete
    int spaceTicks_{0};

    std::deque<record::UnfinishedTake> toFinalize_; ///< recorded takes waiting for their final video, oldest first
    record::UnfinishedTake finalizing_;             ///< the take `job_` works on
    std::unique_ptr<record::FinalizeJob> job_;

    std::vector<record::UnfinishedTake> unfinished_;
    std::uint64_t droppedAudio_{0};
    std::uint64_t droppedVideo_{0};
    bool videoLossSeen_{false};       // enough video lost in the current or last take for the picture to show it
    double peakCpuLoad_{0.0};         // of the current or last take
    std::optional<int> xrunsAtStart_; // the device counts them since it started
    int xruns_{0};
    std::optional<std::filesystem::path> savedTake_;
    std::optional<RecordingProblem> problem_;
};

} // namespace gc::application
