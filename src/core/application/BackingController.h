// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"
#include "core/audio/AudioEngine.h"
#include "core/audio/ports/BackingLoader.h"
#include "core/base/Error.h"
#include "core/base/Log.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace gc::application {

/// The backing track: loads the song off the main thread at the device's rate, hands it to the engine, keeps the
/// playhead and starts and stops playback. Main thread only.
class BackingController {
public:
    /// Columns of the waveform: more than the strip has pixels on a common screen.
    static constexpr std::size_t waveformColumns = 2'000;

    BackingController(const audio::BackingLoader& loader, audio::AudioEngine& engine, Log& log);
    BackingController(const BackingController&) = delete;
    BackingController& operator=(const BackingController&) = delete;
    BackingController(BackingController&&) = delete;
    BackingController& operator=(BackingController&&) = delete;
    /// Cancels a load that still runs.
    ~BackingController();

    /// Loads `file` (replacing the song) and puts the playhead at `playheadSeconds`.
    void choose(std::filesystem::path file, double playheadSeconds);
    void remove();
    /// The start cursor, kept within the song. While the song plays, it goes on from there.
    void setPlayhead(double seconds);
    /// Plays from the playhead, or stops. Does nothing until the song is ready and a device runs.
    void togglePlayback();
    /// Follows the loading and the device's rate (30 Hz refresh).
    void poll();

    /// The song can be played: it is in the engine, at the rate of the device that runs now.
    [[nodiscard]] bool ready() const;
    /// Wait for it before a take: a moment later the song would be part of it.
    [[nodiscard]] bool loading() const { return job_ != nullptr; }
    [[nodiscard]] double playhead() const noexcept { return playhead_; }
    [[nodiscard]] const std::filesystem::path& file() const noexcept { return file_; }
    /// Everything but the track's volume, mute, level and plugins.
    [[nodiscard]] BackingState state() const;

private:
    struct Job;

    void load();
    void finishLoading();
    /// The device's rate; the song's own (0) while none runs.
    [[nodiscard]] double wantedRate() const { return engine_.format().sampleRate; }

    const audio::BackingLoader& loader_;
    audio::AudioEngine& engine_;
    Log& log_;
    std::filesystem::path file_; ///< empty: none
    double playhead_{0.0};
    std::unique_ptr<Job> job_; ///< while loading
    double loadedRate_{0.0};   ///< of the song in the engine; 0 when there is none
    double duration_{0.0};
    std::shared_ptr<const std::vector<float>> waveform_;
    std::optional<Error> problem_;
};

} // namespace gc::application
