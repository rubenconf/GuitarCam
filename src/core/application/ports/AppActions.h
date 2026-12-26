// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/AudioEngine.h"
#include "core/audio/InputSource.h"
#include "core/video/Camera.h"

#include <cstddef>
#include <string>

namespace gc::application {

/// Driving port: the user's intents, as the UI expresses them.
/// Components call only this interface; `AppController` implements it. Main thread only.
class AppActions {
public:
    AppActions() = default;
    AppActions(const AppActions&) = delete;
    AppActions& operator=(const AppActions&) = delete;
    AppActions(AppActions&&) = delete;
    AppActions& operator=(AppActions&&) = delete;
    virtual ~AppActions() = default;

    /// The user asked to close the application.
    virtual void quit() = 0;
    /// Show the audio device settings (driver, device, rate, buffer, channels).
    virtual void openAudioSettings() = 0;
    /// Try the chosen audio device again after it was unavailable or lost.
    virtual void retryAudioDevice() = 0;

    virtual void selectTrackInput(audio::InputSource input) = 0;
    virtual void setTrackGainDb(float gainDb) = 0;
    virtual void setTrackMuted(bool muted) = 0;
    virtual void setMonitorGainDb(float gainDb) = 0;
    virtual void selectMonitorOutputs(audio::OutputPair outputs) = 0;
    /// The player has read the hint about the interface's direct monitoring; never show it again.
    virtual void dismissDirectMonitorHint() = 0;

    // Backing track. The file, the playhead and playback do not change while a take records.
    /// Loads the song in `file` (a UTF-8 path) and puts the playhead at its start.
    virtual void chooseBackingFile(std::string file) = 0;
    virtual void removeBacking() = 0;
    /// Plays from the playhead, or stops (`Space`).
    virtual void togglePlayback() = 0;
    /// Where Play and Record start; a song that plays goes on from there.
    virtual void setPlayhead(double seconds) = 0;
    virtual void setBackingGainDb(float gainDb) = 0;
    virtual void setBackingMuted(bool muted) = 0;

    // Plugins. They act on the chain the Plugins panel shows: slots are indices into AppState::shownPlugins().
    virtual void showPluginsOf(audio::TrackId track) = 0;
    virtual void scanPlugins() = 0;
    virtual void cancelPluginScan() = 0;
    virtual void setPluginSearch(std::string text) = 0;
    virtual void addPlugin(std::string id) = 0;
    /// Scans one plugin file and adds its first effect to the chain.
    virtual void addPluginFromFile(std::string file) = 0;
    virtual void removePlugin(std::size_t slot) = 0;
    virtual void movePlugin(std::size_t from, std::size_t to) = 0;
    virtual void setPluginBypassed(std::size_t slot, bool bypassed) = 0;
    virtual void openPluginEditor(std::size_t slot) = 0;
    virtual void closePluginEditor(std::size_t slot) = 0;
    virtual void dismissPluginProblem() = 0;
    /// The player has read that plugins were restored bypassed after a crash.
    virtual void dismissSafeMode() = 0;
    /// Lists the connected cameras and opens the mode picker on the chosen one (or the first).
    virtual void openCameraPicker() = 0;
    /// Shows the modes of another camera in the open picker.
    virtual void selectCamera(std::string id) = 0;
    /// Closes the picker and starts the picker's camera in `mode`; remembered for the next start.
    virtual void chooseCameraMode(video::CameraMode mode) = 0;
    /// Closes the picker; the running camera keeps running.
    virtual void cancelCameraPicker() = 0;
    /// Tries the chosen camera again (after it was missing, busy, blocked or lost).
    virtual void retryCamera() = 0;
    /// Stops the camera and forgets the choice.
    virtual void turnOffCamera() = 0;

    // Recording. While a take records, intents that change the device, the input, the camera or the chain's
    // structure do nothing.
    /// Starts a take (after the countdown, if one is set), cancels the countdown, or ends the take (`R`). Does nothing
    /// while a take is finalized or the song loads.
    virtual void toggleRecording() = 0;
    /// 0 = Record starts at once.
    virtual void setCountdownSeconds(int seconds) = 0;
    /// While a phone still sends the take's video, makes the file with what has arrived. Otherwise stops making the
    /// final file; the take's stems and video stay, and the next start offers to finish it.
    virtual void cancelFinalize() = 0;
    virtual void dismissRecordingProblem() = 0;
    /// Makes the final file of the unfinished take in `AppState::recording`.
    virtual void finalizeUnfinishedTake() = 0;
    /// Leaves that take's files as they are and does not offer it again.
    virtual void keepUnfinishedTake() = 0;
    /// Where new takes go (a UTF-8 path); empty: the default folder.
    virtual void setTakesFolder(std::string folder) = 0;
    /// Manual sync corrections, for the takes recorded from now on. The camera one is kept per camera.
    virtual void setInstrumentOffsetMs(double milliseconds) = 0;
    virtual void setCameraOffsetMs(double milliseconds) = 0;
};

} // namespace gc::application
