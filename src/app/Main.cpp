// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/ffmpeg/audio/FfmpegBackingLoader.h"
#include "adapters/ffmpeg/capture/FfmpegCameraStream.h"
#include "adapters/ffmpeg/capture/FfmpegPreviewDecoder.h"
#include "adapters/ffmpeg/capture/FfmpegVideoSink.h"
#include "adapters/ffmpeg/cli/FfmpegMediaFinalizer.h"
#include "adapters/juce/audio_device/JuceAudioDevice.h"
#include "adapters/juce/audio_files/JuceAudioFileWriters.h"
#include "adapters/juce/plugin_host/JucePluginHost.h"
#include "adapters/juce/plugin_host/PluginScanWorker.h"
#include "adapters/juce/runtime/JuceAppLifecycle.h"
#include "adapters/juce/runtime/JuceAppPaths.h"
#include "adapters/juce/runtime/JuceInstanceLock.h"
#include "adapters/juce/runtime/JuceLogFile.h"
#include "adapters/juce/runtime/JuceTimer.h"
#include "adapters/juce/runtime/LocalClock.h"
#include "adapters/juce/runtime/PathConversion.h"
#include "adapters/juce/store/JuceDocumentStore.h"
#include "adapters/juce/store/JuceTakeMetadataStore.h"
#include "adapters/juce/ui/Dialogs.h"
#include "adapters/juce/ui/MainWindow.h"
#include "adapters/juce/ui/Theme.h"
#include "adapters/net/phone/PhoneHttpServer.h"
#include "adapters/os/ChildProcess.h"
#include "adapters/os/OsCameraCatalog.h"
#include "adapters/os/OsPowerGuard.h"
#include "core/application/AppController.h"
#include "core/audio/AudioEngine.h"
#include "core/base/Log.h"
#include "core/video/FrameBuffer.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <system_error>

namespace {

constexpr const char* instanceLockName = "GuitarCam-single-instance";
constexpr std::size_t logSessionsToKeep = 10;
constexpr int firstPaintMs = 100; // enough for the new window to appear

std::optional<std::uintmax_t> freeSpace(const std::filesystem::path& folder)
{
    std::error_code error;
    const auto space = std::filesystem::space(folder, error);
    return error ? std::nullopt : std::optional{space.available};
}

/// JUCE entry point and composition root: builds the object graph and owns it.
class Application final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }

    // The plugin-scanner worker runs this same executable, so JUCE's own single-instance check stays
    // off; InstanceLock enforces one GUI instance instead.
    bool moreThanOneInstanceAllowed() override { return true; }

    void initialise(const juce::String& commandLine) override
    {
        // Started by the app to scan plugins: no window, no log, no instance lock.
        scanWorker_ =
            gc::adapters::PluginScanWorker::startIfRequested(commandLine, gc::adapters::standardPluginFormats());
        if (scanWorker_ != nullptr) {
            return;
        }

        // Created here, not as a member: typefaces need JUCE's GUI subsystem, which starts after construction.
        lookAndFeel_ = std::make_unique<gc::adapters::theme::LookAndFeel>();
        juce::Desktop::getInstance().setDefaultLookAndFeel(lookAndFeel_.get());

        if (controller_.start() == gc::application::StartOutcome::AlreadyRunning) {
            std::cerr << "GuitarCam is already running.\n";
            gc::adapters::showAlreadyRunning([this] { controller_.quit(); });
            return;
        }

        // Only the running instance logs, so a second start never rotates the first one's log files.
        const auto title = getApplicationName() + " " + getApplicationVersion();
        const auto logsFolder = paths_.dataDirectory() / "logs";
        logFile_ = std::make_unique<gc::adapters::JuceLogFile>(logsFolder,
            (title + " on " + juce::SystemStats::getOperatingSystemName()).toStdString(), logSessionsToKeep);
        log_ = std::make_unique<gc::Log>(*logFile_);
        log_->info("Started");

        store_ = std::make_unique<gc::adapters::JuceDocumentStore>(gc::adapters::toFile(paths_.dataDirectory()));
        audioDevice_ = std::make_unique<gc::adapters::JuceAudioDevice>();
        pluginHost_ = std::make_unique<gc::adapters::JucePluginHost>(gc::adapters::JucePluginHost::Options{
            .workerExecutable = juce::File::getSpecialLocation(juce::File::currentExecutableFile),
            .formats = [] { return gc::adapters::standardPluginFormats(); },
            .perPluginTimeout = std::chrono::seconds{30}});
        cameraCatalog_ = std::make_unique<gc::adapters::OsCameraCatalog>();
        cameraStream_ = std::make_unique<gc::adapters::FfmpegCameraStream>();
        phoneServer_ = std::make_unique<gc::adapters::PhoneHttpServer>(gc::adapters::PhoneHttpServer::Options{
            .certificateFolder = paths_.dataDirectory() / "phone", .address = std::nullopt});
        previewDecoder_ = std::make_unique<gc::adapters::FfmpegPreviewDecoder>();
        videoSink_ = std::make_unique<gc::adapters::FfmpegVideoSink>();
        const auto executable = juce::File::getSpecialLocation(juce::File::currentExecutableFile);
        finalizer_ = std::make_unique<gc::adapters::FfmpegMediaFinalizer>(
            gc::adapters::locateFfmpeg(gc::adapters::toPath(executable.getParentDirectory())));
        mainWindow_ = std::make_unique<gc::adapters::MainWindow>(title, controller_, preview_,
            gc::adapters::AppFolders{
                .logs = logsFolder, .licences = gc::adapters::toPath(executable.getSiblingFile("licenses"))});
        // The window draws itself first: restoring the plugins and opening the devices keeps the main thread busy for
        // seconds.
        juce::Timer::callAfterDelay(firstPaintMs, [this] { runController(); });
    }

    void runController()
    {
        controller_.run(gc::application::AppServices{.log = *log_,
            .store = *store_,
            .audioDevice = *audioDevice_,
            .engine = engine_,
            .backingLoader = backingLoader_,
            .pluginHost = *pluginHost_,
            .cameraCatalog = *cameraCatalog_,
            .cameraStream = *cameraStream_,
            .phoneServer = *phoneServer_,
            .previewDecoder = *previewDecoder_,
            .preview = preview_,
            .recording = {.audioFiles = audioFiles_,
                .videoSink = *videoSink_,
                .finalizer = *finalizer_,
                .metadata = takeMetadata_,
                .power = powerGuard_,
                .defaultTakesFolder = paths_.defaultTakesDirectory(),
                .appVersion = getApplicationVersion().toStdString(),
                .localTime = gc::adapters::localNow,
                .freeSpace = freeSpace},
            .timer = timer_,
            .observer = *mainWindow_});
    }

    void shutdown() override
    {
        if (scanWorker_ != nullptr) {
            scanWorker_.reset();
            return;
        }
        // The device stops calling the engine before anything it uses goes away.
        controller_.stop();
        pluginHost_.reset(); // after the plugins and their editors are gone
        mainWindow_.reset();
        finalizer_.reset();
        videoSink_.reset();
        previewDecoder_.reset(); // the capture and preview threads stopped with the controller
        phoneServer_.reset();
        cameraStream_.reset();
        cameraCatalog_.reset();
        audioDevice_.reset();
        store_.reset();
        if (log_ != nullptr) {
            log_->info("Quit");
        }
        juce::Desktop::getInstance().setDefaultLookAndFeel(nullptr);
        lookAndFeel_.reset();
    }

    void systemRequestedQuit() override { controller_.quit(); }

    void anotherInstanceStarted(const juce::String& /*commandLine*/) override {}

private:
    std::unique_ptr<gc::adapters::PluginScanWorker> scanWorker_;
    gc::adapters::JuceInstanceLock instanceLock_{instanceLockName};
    gc::adapters::JuceAppLifecycle lifecycle_;
    gc::adapters::JuceAppPaths paths_;
    gc::application::AppController controller_{instanceLock_, lifecycle_};
    std::unique_ptr<gc::adapters::JuceLogFile> logFile_;
    std::unique_ptr<gc::Log> log_;
    gc::audio::AudioEngine engine_;
    gc::adapters::FfmpegBackingLoader backingLoader_;
    gc::adapters::JuceTimer timer_;
    gc::video::FrameBuffer preview_;
    gc::adapters::JuceAudioFileWriters audioFiles_;
    gc::adapters::JuceTakeMetadataStore takeMetadata_;
    gc::adapters::OsPowerGuard powerGuard_;
    std::unique_ptr<gc::adapters::JuceDocumentStore> store_;
    std::unique_ptr<gc::adapters::JuceAudioDevice> audioDevice_;
    std::unique_ptr<gc::adapters::JucePluginHost> pluginHost_;
    std::unique_ptr<gc::adapters::OsCameraCatalog> cameraCatalog_;
    std::unique_ptr<gc::adapters::FfmpegCameraStream> cameraStream_;
    std::unique_ptr<gc::adapters::PhoneHttpServer> phoneServer_;
    std::unique_ptr<gc::adapters::FfmpegPreviewDecoder> previewDecoder_;
    std::unique_ptr<gc::adapters::FfmpegVideoSink> videoSink_;
    std::unique_ptr<gc::adapters::FfmpegMediaFinalizer> finalizer_;
    std::unique_ptr<gc::adapters::theme::LookAndFeel> lookAndFeel_;
    std::unique_ptr<gc::adapters::MainWindow> mainWindow_;
};

} // namespace

START_JUCE_APPLICATION(Application)
