// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"
#include "core/application/RecordingController.h"
#include "core/application/ports/AppActions.h"
#include "core/application/ports/AppLifecycle.h"
#include "core/application/ports/AppStateObserver.h"
#include "core/application/ports/InstanceLock.h"
#include "core/application/ports/Timer.h"
#include "core/audio/AudioEngine.h"
#include "core/audio/ports/AudioDevice.h"
#include "core/audio/ports/BackingLoader.h"
#include "core/base/Log.h"
#include "core/plugins/ports/PluginHost.h"
#include "core/session/ports/DocumentStore.h"
#include "core/video/FrameBuffer.h"
#include "core/video/ports/CameraCatalog.h"
#include "core/video/ports/CameraStream.h"
#include "core/video/ports/PhoneServer.h"
#include "core/video/ports/PreviewDecoder.h"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

namespace gc::application {

enum class StartOutcome : std::uint8_t {
    Started,        ///< This is the only GuitarCam instance: show the main window.
    AlreadyRunning, ///< Another instance holds the lock: tell the user and quit.
};

/// What the running application works with; created by the composition root once `start` succeeded,
/// and alive until `stop` returns.
struct AppServices {
    Log& log;
    session::DocumentStore& store;
    audio::AudioDevice& audioDevice;
    audio::AudioEngine& engine;
    const audio::BackingLoader& backingLoader;
    plugins::PluginHost& pluginHost;
    video::CameraCatalog& cameraCatalog;
    video::CameraStream& cameraStream;
    video::PhoneServer& phoneServer;
    video::PreviewDecoder& previewDecoder;
    /// Where preview frames are left for the UI (shared with the view by the composition root).
    video::FrameBuffer& preview;
    RecordingServices recording;
    Timer& timer;
    AppStateObserver& observer;
};

/// The application's use cases: implements the UI's intents on top of the driven ports.
/// Main thread only.
class AppController final : public AppActions {
public:
    /// How often meters and telemetry are refreshed (30 Hz).
    static constexpr std::chrono::milliseconds refreshInterval{33};
    /// Refreshes after the start before the plugins get their saved settings: about 3 s, what a large
    /// amplifier simulation needs to finish starting by itself.
    static constexpr int pluginStartTicks = 90;
    /// Session changes are written after this many quiet refreshes (about 1 s).
    static constexpr int sessionSaveDelayTicks = 30;
    /// Plugin states are captured this often while stopped (every 60 s).
    static constexpr int stateCaptureTicks = 1'800;
    /// Name of the document that marks a running app: left behind by a crash.
    static constexpr std::string_view runningMarker = "running";
    AppController(InstanceLock& instanceLock, AppLifecycle& lifecycle) noexcept;
    AppController(const AppController&) = delete;
    AppController& operator=(const AppController&) = delete;
    AppController(AppController&&) = delete;
    AppController& operator=(AppController&&) = delete;
    ~AppController() override;

    /// Decides whether this process may run as the GuitarCam instance.
    [[nodiscard]] StartOutcome start();

    /// Loads settings and session, applies the session to the engine, opens the audio device, starts the
    /// 30 Hz refresh and shows the first state.
    void run(const AppServices& services);
    /// Saves pending changes, stops the refresh, closes the audio device and lets go of the services.
    /// Safe to call when not running.
    void stop();

    void quit() override;
    void openAudioSettings() override;
    void retryAudioDevice() override;
    void selectTrackInput(audio::InputSource input) override;
    void setTrackGainDb(float gainDb) override;
    void setTrackMuted(bool muted) override;
    void setMonitorGainDb(float gainDb) override;
    void selectMonitorOutputs(audio::OutputPair outputs) override;
    void dismissDirectMonitorHint() override;
    void chooseBackingFile(std::string file) override;
    void removeBacking() override;
    void togglePlayback() override;
    void setPlayhead(double seconds) override;
    void setBackingGainDb(float gainDb) override;
    void setBackingMuted(bool muted) override;
    void showPluginsOf(audio::TrackId track) override;
    void scanPlugins() override;
    void cancelPluginScan() override;
    void setPluginSearch(std::string text) override;
    void addPlugin(std::string id) override;
    void addPluginFromFile(std::string file) override;
    void removePlugin(std::size_t slot) override;
    void movePlugin(std::size_t from, std::size_t to) override;
    void setPluginBypassed(std::size_t slot, bool bypassed) override;
    void openPluginEditor(std::size_t slot) override;
    void closePluginEditor(std::size_t slot) override;
    void dismissPluginProblem() override;
    void dismissSafeMode() override;
    void openCameraPicker() override;
    void selectCamera(std::string id) override;
    void chooseCameraMode(video::CameraMode mode) override;
    void cancelCameraPicker() override;
    void retryCamera() override;
    void turnOffCamera() override;
    void toggleRecording() override;
    void setCountdownSeconds(int seconds) override;
    void cancelFinalize() override;
    void dismissRecordingProblem() override;
    void finalizeUnfinishedTake() override;
    void keepUnfinishedTake() override;
    void setTakesFolder(std::string folder) override;
    void setInstrumentOffsetMs(double milliseconds) override;
    void setCameraOffsetMs(double milliseconds) override;

    [[nodiscard]] AppState state() const;

private:
    struct Running;

    /// The device opened, changed, was lost or failed to open.
    void audioChanged();
    /// True (and nothing else happens) while a take records: the structure must not change.
    [[nodiscard]] bool structureLocked() const;
    void startTake();
    void tick();
    void publish();

    InstanceLock& instanceLock_;
    AppLifecycle& lifecycle_;
    std::unique_ptr<Running> running_;
};

} // namespace gc::application
