// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/MeterBallistics.h"
#include "core/audio/AudioEngine.h"
#include "core/audio/InputSource.h"
#include "core/audio/Transport.h"
#include "core/audio/ports/AudioDevice.h"
#include "core/base/Error.h"
#include "core/video/Camera.h"
#include "core/video/ports/PhoneServer.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace gc::application {

enum class AudioDeviceStatus : std::uint8_t {
    NoDevice,    ///< No device is chosen (the user picked none) or none has been opened yet.
    Running,     ///< The device is open and calling the engine.
    Unavailable, ///< The chosen device could not be opened: missing, or in use by another program.
    Lost,        ///< The device stopped while running (unplugged, driver error); audio is off.
};

struct AudioState {
    AudioDeviceStatus status{AudioDeviceStatus::NoDevice};
    std::optional<audio::DeviceSetup> setup; ///< present when Running
    std::string deviceName;                  ///< the device a problem is about (Unavailable, Lost)
    audio::DeviceTelemetry telemetry;        ///< refreshed at 30 Hz while Running
};

/// One plugin of the track's chain as the UI shows it.
struct PluginSlotView {
    std::string name;
    std::string vendor;
    bool bypassed{false};
    bool missing{false}; ///< not installed or failed to load; its saved settings are kept
    bool loading{false}; ///< starting up; not heard yet
    bool hasEditor{false};
    bool editorOpen{false};

    bool operator==(const PluginSlotView&) const = default;
};

/// A plugin the browser offers.
struct PluginChoice {
    std::string id;
    std::string name;
    std::string vendor;

    bool operator==(const PluginChoice&) const = default;
};

/// The plugin browser: search results and scan progress.
struct PluginBrowserState {
    bool scanning{false};
    std::size_t scanDone{0};
    std::size_t scanTotal{0};
    std::string scanCurrent;
    std::string search;
    std::vector<PluginChoice> results;
    std::size_t knownCount{0};  ///< effects in the catalogue
    std::size_t failedCount{0}; ///< files skipped because they failed to scan
};

/// The instrument track.
struct TrackState {
    audio::InputSource input;
    float gainDb{0.0F};
    bool muted{false};
    MeterReading meterLeft;
    MeterReading meterRight;
    std::vector<PluginSlotView> plugins; ///< in processing order
    std::size_t pluginLatencyFrames{0};  ///< delay added by the plugins that are on
};

enum class BackingStatus : std::uint8_t {
    None,    ///< no song chosen
    Loading, ///< being read; a take waits for it
    Ready,
    Failed, ///< `problem` says why (moved, not a song, too long…)
};

/// The backing track.
struct BackingState {
    BackingStatus status{BackingStatus::None};
    std::string name; ///< the song's file name
    std::optional<Error> problem;
    double durationSeconds{0.0};
    double playheadSeconds{0.0};           ///< where Play and Record start
    std::optional<double> positionSeconds; ///< what plays now; nothing while stopped
    /// Level of the song over its length, 0 to 1, in equal parts; shared because the state is copied 30 times a second.
    std::shared_ptr<const std::vector<float>> waveform;
    float gainDb{0.0F};
    bool muted{false};
    MeterReading meterLeft;
    MeterReading meterRight;
    std::vector<PluginSlotView> plugins; ///< in processing order
};

enum class CameraStatus : std::uint8_t {
    Off,         ///< No camera chosen, or the player turned it off.
    Opening,     ///< Starting the chosen camera.
    Running,     ///< Frames are arriving.
    NotFound,    ///< The chosen camera is not connected.
    Busy,        ///< It could not be started: in use by another program, or blocked by the system's privacy settings.
    Blocked,     ///< The system refused access to it.
    Unsupported, ///< It does not offer the chosen mode any more, or refused it.
    Lost,        ///< It stopped sending while running (unplugged); video is off.
    WaitingForPhone, ///< The phone page is ready; no phone has opened it, or it went away.
    NoNetwork,       ///< The PC is in no network where a phone could find it.
    PhonePageFailed, ///< The phone page could not be opened.
};

/// A connected camera the player can choose.
struct CameraChoice {
    std::string id;
    std::string name;
};

/// The mode picker dialog: the modes of one camera, nothing preselected.
struct CameraPickerState {
    bool open{false};
    std::string deviceId; ///< whose modes are listed
    std::vector<video::CameraMode> modes;
};

/// The id of the phone among the cameras.
inline constexpr const char* phoneCameraId = "phone";

/// The phone as the camera, while it is the chosen one and its page is open.
struct PhoneState {
    video::PhoneAddress address;
    bool waitingLong{false};    ///< nobody has come for a while: something may be in the way
    std::string name;           ///< of the phone connected, empty without one
    bool compressesVideo{true}; ///< false: it can only send images, with less quality
};

struct CameraState {
    CameraStatus status{CameraStatus::Off};
    std::string deviceName; ///< the chosen camera, also when it is missing
    std::optional<video::CameraMode> mode;
    double measuredFps{0.0}; ///< frames that arrived in the last second, while Running
    std::vector<CameraChoice> devices;
    CameraPickerState picker;
    std::optional<PhoneState> phone;
};

/// What the player hears.
struct MonitorState {
    float gainDb{0.0F};
    audio::OutputPair outputs;
};

/// What went wrong with a take; `error` says why.
struct RecordingProblem {
    enum class Kind : std::uint8_t {
        NotStarted,    ///< nothing was recorded
        AudioStopped,  ///< the audio device was lost or changed: the take ended there
        EndedEarly,    ///< the take could not go on (disk full, a write failed)
        VideoCutShort, ///< the phone went away: the sound is whole, the picture stops where the phone did
        Empty,         ///< stopped before any sound arrived
        NotFinalized,  ///< the final file could not be made; the take's files are kept
    };
    Kind kind{Kind::NotStarted};
    Error error;
};

/// The take being recorded, the final videos being made, and what became of the last take.
struct RecordingState {
    audio::TransportState transport{audio::TransportState::Stopped};
    double elapsedSeconds{0.0};             ///< recorded so far, while Recording
    std::uint64_t droppedAudioFrames{0};    ///< the writers fell behind (current or last take)
    std::uint64_t droppedVideoFrames{0};    ///< lost (current or last take), once enough for the picture to show it
    std::optional<double> receivingSeconds; ///< Stopping waits for this much video from the phone
    double finalizeProgress{0.0};           ///< 0 to 1, of the final video being made
    std::size_t videosToMake{0}; ///< final videos still to make, in the background, the one being made included
    std::optional<std::filesystem::path> savedTake;      ///< folder of the last take finalized in this run
    std::optional<RecordingProblem> problem;             ///< until dismissed
    std::optional<std::filesystem::path> unfinishedTake; ///< a take of an earlier run that can still be finalized
    std::filesystem::path takesFolder;                   ///< where new takes go
    double instrumentOffsetMs{0.0};
    double cameraOffsetMs{0.0};       ///< of the chosen camera
    int countdownSeconds{0};          ///< how long Record waits before the take starts; 0 = not at all
    std::optional<int> countdownLeft; ///< seconds until the take starts, while it waits

    /// While a take records, the device, the input, the camera and the chain's structure cannot change.
    [[nodiscard]] bool structureLocked() const noexcept { return transport == audio::TransportState::Recording; }
};

/// The largest manual sync correction, either way.
inline constexpr double maxSyncOffsetMs = 1'000.0;

/// The longest countdown before a take.
inline constexpr int maxCountdownSeconds = 60;

/// Read-only snapshot of everything the UI shows.
struct AppState {
    AudioState audio;
    TrackState track;
    BackingState backing;
    MonitorState monitor;
    /// First run: remind the player to turn off the interface's own direct monitoring.
    bool showDirectMonitorHint{false};
    /// Stored documents that could not be used and were reset to defaults: the backup file name of
    /// each (empty when the file could not be moved aside).
    std::vector<std::string> resetDocuments;
    PluginBrowserState pluginBrowser;
    /// Whose chain the Plugins panel shows; the plugin intents act on it.
    audio::TrackId pluginTrack{audio::TrackId::Instrument};
    /// The last plugin action that failed (load, scan, add from file), until dismissed.
    std::optional<Error> pluginProblem;
    /// The last run did not end cleanly: plugins were restored bypassed, until dismissed.
    bool safeMode{false};
    CameraState camera;
    RecordingState recording;

    [[nodiscard]] const std::vector<PluginSlotView>& shownPlugins() const noexcept
    {
        return pluginTrack == audio::TrackId::Backing ? backing.plugins : track.plugins;
    }
};

} // namespace gc::application
