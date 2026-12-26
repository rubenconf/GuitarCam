// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/AppController.h"

#include "core/application/AudioDeviceController.h"
#include "core/application/BackingController.h"
#include "core/application/CameraController.h"
#include "core/application/CatalogDocument.h"
#include "core/application/MeterBallistics.h"
#include "core/application/PluginChain.h"
#include "core/application/SessionMapping.h"
#include "core/application/StoredDocument.h"
#include "core/audio/Decibels.h"
#include "core/session/Session.h"
#include "core/session/Settings.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>

namespace gc::application {

namespace {

constexpr std::string_view runningRoot = "GuitarCamRunning";

/// Writes the running marker: `cleanExit` false while running, true after a normal quit.
void markRunning(session::DocumentStore& store, Log& log, bool cleanExit)
{
    session::Document marker{.type = std::string{runningRoot}, .attributes = {}, .children = {}};
    marker.setAttribute("cleanExit", cleanExit ? "true" : "false");
    if (auto saved = store.save(AppController::runningMarker, marker); !saved) {
        log.warn("Could not write the running marker ({})", saved.error().message);
    }
}

/// True when the last run did not end cleanly (crash, killed, power loss).
bool lastRunCrashed(session::DocumentStore& store)
{
    const auto marker = store.load(AppController::runningMarker);
    return marker && marker->type == runningRoot && marker->attribute("cleanExit") == "false";
}

/// One track's level, as the UI shows it.
struct TrackMeter {
    MeterBallistics left;
    MeterBallistics right;
    MeterReading leftReading;
    MeterReading rightReading;

    void update(audio::PeakMeter::Peaks peaks, double elapsedSeconds)
    {
        leftReading = left.update(peaks.left, elapsedSeconds);
        rightReading = right.update(peaks.right, elapsedSeconds);
    }
};

constexpr int ticksFor(int seconds)
{
    return static_cast<int>(std::chrono::seconds{seconds} / AppController::refreshInterval);
}

} // namespace

struct AppController::Running {
    Running(const AppServices& services, AppController& owner)
        : observer(services.observer)
        , engine(services.engine)
        , pluginHost(services.pluginHost)
        , store(services.store)
        , log(services.log)
        , timer(services.timer)
        , settings(services.store, services.log, session::Settings::documentName, session::settingsFromDocument,
              session::toDocument)
        , session(services.store, services.log, session::Session::documentName, session::sessionFromDocument,
              session::toDocument)
        , catalog(services.store, services.log, catalogDocumentName, catalogFromDocument, toDocument)
        , chain(services.pluginHost, services.engine, services.log)
        , backingChain(services.pluginHost, services.engine, services.log, audio::TrackId::Backing)
        , backing(services.backingLoader, services.engine, services.log)
        , camera(services.cameraCatalog, services.cameraStream, services.phoneServer, services.previewDecoder,
              services.preview, settings, services.log)
        , recording(services.recording, services.engine, camera, settings, services.log)
        , audio(services.audioDevice, services.engine, settings, services.log, [&owner] { owner.audioChanged(); })
    {}

    /// Sends the whole session to the engine (at start, before the device opens).
    void applySession()
    {
        const auto& value = session.value();
        engine.setTrackInput(inputFromText(value.track.input));
        engine.setTrackGain(audio::dbToGain(value.track.gainDb));
        engine.setTrackGain(audio::dbToGain(value.backing.track.gainDb), audio::TrackId::Backing);
        engine.setMonitorGain(audio::dbToGain(value.monitor.gainDb));
        engine.setMonitorOutputs({.left = value.monitor.outputLeft, .right = value.monitor.outputRight});
        applyMutes();
    }

    /// The last step of the start, so the camera is already opening while the plugins load.
    void loadPlugins()
    {
        const auto& value = session.value();
        chain.restore(pluginsFromSession(value.track.plugins), safeMode);
        backingChain.restore(pluginsFromSession(value.backing.track.plugins), safeMode);
    }

    /// A track whose plugins are not ready is silent: the player never hears it without them.
    void applyMutes()
    {
        const auto& value = session.value();
        engine.setTrackMuted(value.track.muted || (!pluginsHeard && !value.track.plugins.empty()));
        engine.setTrackMuted(value.backing.track.muted || (!pluginsHeard && !value.backing.track.plugins.empty()),
            audio::TrackId::Backing);
    }

    /// Both chains ready to be heard, recorded and changed.
    void finishRestore()
    {
        chain.finishRestore();
        backingChain.finishRestore();
        pluginsHeard = true;
        applyMutes();
    }

    /// Captures plugin states and records both chains in the session.
    void storeChains()
    {
        chain.captureStates();
        backingChain.captureStates();
        recordChains();
    }
    void recordChains()
    {
        changeSession([this](session::Session& s) {
            s.track.plugins = toSessionPlugins(chain.stored());
            s.backing.track.plugins = toSessionPlugins(backingChain.stored());
        });
    }
    /// The chain the Plugins panel shows.
    [[nodiscard]] PluginChain& shownChain() { return chainOf(shownTrack); }
    [[nodiscard]] PluginChain& chainOf(audio::TrackId track)
    {
        return track == audio::TrackId::Backing ? backingChain : chain;
    }
    [[nodiscard]] std::vector<PluginSlotView> slotViews(const PluginChain& shown) const
    {
        std::vector<PluginSlotView> views;
        for (const auto& slot : shown.slots()) {
            const auto* instance = slot.instance.get();
            views.push_back({.name = slot.stored.description.name,
                .vendor = slot.stored.description.vendor,
                .bypassed = slot.stored.bypassed,
                .missing = instance == nullptr,
                .loading = slot.restorePending,
                .hasEditor = slot.hasEditor,
                .editorOpen = instance != nullptr && pluginHost.editorOpen(*instance)});
        }
        return views;
    }

    void storeBacking()
    {
        changeSession([this](session::Session& s) {
            s.backing.file = toText(backing.file());
            s.backing.playheadSeconds = backing.playhead();
        });
    }

    /// Record can start a take now. While the song loads it waits: the take would lack it.
    [[nodiscard]] bool canStartTake() const
    {
        return audio.state().setup.has_value() && recording.canStart() && !backing.loading();
    }

    /// What the take that starts now records.
    [[nodiscard]] TakeSetup takeSetup(const audio::DeviceSetup& device) const
    {
        const auto input = inputFromText(session.value().track.input);
        TakeSetup setup{.device = device,
            .input = session.value().track.input,
            .dryChannels = input.kind == audio::InputSource::Kind::Stereo ? 2 : 1,
            .chainLatencyFrames = chain.latencyFrames(),
            .plugins = {},
            .backing = std::nullopt};
        for (const auto& slot : chain.slots()) {
            setup.plugins.push_back(slot.stored.description.name);
        }
        if (backing.ready()) {
            setup.backing = record::TakeBacking{
                .file = toText(backing.file().filename()), .startSeconds = backing.playhead(), .plugins = {}};
            for (const auto& slot : backingChain.slots()) {
                setup.backing->plugins.push_back(slot.stored.description.name);
            }
        }
        return setup;
    }

    /// Recomputes what the browser lists, after the search text or the catalogue changed.
    void refreshBrowser()
    {
        const auto& value = catalog.value();
        knownPlugins = value.search("").size();
        results.clear();
        for (const auto* plugin : value.search(search)) {
            results.push_back({.id = plugin->id, .name = plugin->name, .vendor = plugin->vendor});
        }
    }

    /// Of the chain the Plugins panel shows.
    [[nodiscard]] plugins::PluginInstance* instanceAt(std::size_t slot)
    {
        const auto& slots = shownChain().slots();
        return slot < slots.size() ? slots[slot].instance.get() : nullptr;
    }

    /// Records a session change; it is saved after `sessionSaveDelayTicks` quiet refreshes.
    template <typename Change>
    void changeSession(Change&& change)
    {
        session.update(std::forward<Change>(change));
        quietTicks = 0;
    }

    AppStateObserver& observer;
    audio::AudioEngine& engine;
    plugins::PluginHost& pluginHost;
    session::DocumentStore& store;
    Log& log;
    Timer& timer;
    StoredDocument<session::Settings> settings;
    StoredDocument<session::Session> session;
    StoredDocument<plugins::PluginCatalog> catalog;
    PluginChain chain; // declared before `audio`: destroyed after the device has stopped
    PluginChain backingChain;
    audio::TrackId shownTrack{audio::TrackId::Instrument};
    BackingController backing;
    CameraController camera;
    RecordingController recording; // likewise, and before the camera it records from
    AudioDeviceController audio;
    std::optional<audio::DeviceSetup> takeDevice; // the device the take being recorded started with
    int countdownTicks{0};                        // refreshes until the take starts; 0 = no countdown
    TrackMeter trackMeter;
    TrackMeter backingMeter;
    int quietTicks{0};
    int captureTicks{0};
    int pluginTicks{0}; // refreshes since the plugins were loaded
    bool safeMode{false};
    bool pluginsHeard{false}; // the plugins of the last run have their settings
    bool scanActive{false};
    plugins::ScanProgress scanProgress;
    std::string search;
    std::vector<PluginChoice> results; // what the browser lists for `search`
    std::size_t knownPlugins{0};
    std::optional<Error> pluginProblem;
};

AppController::AppController(InstanceLock& instanceLock, AppLifecycle& lifecycle) noexcept
    : instanceLock_(instanceLock)
    , lifecycle_(lifecycle)
{}

// NOLINTNEXTLINE(bugprone-exception-escape): locking a mutex throws only when it is misused
AppController::~AppController()
{
    stop();
}

StartOutcome AppController::start()
{
    return instanceLock_.tryAcquire() ? StartOutcome::Started : StartOutcome::AlreadyRunning;
}

void AppController::run(const AppServices& services)
{
    running_ = std::make_unique<Running>(services, *this);
    running_->safeMode = lastRunCrashed(services.store);
    if (running_->safeMode) {
        services.log.warn("The last run did not end cleanly: plugins are restored bypassed (safe mode)");
    }
    markRunning(services.store, services.log, false);
    running_->refreshBrowser();
    running_->applySession();
    running_->audio.start();
    const auto& song = running_->session.value().backing;
    running_->backing.choose(pathFromText(song.file), song.playheadSeconds); // once the device's rate is known
    running_->camera.start();
    running_->loadPlugins();
    running_->recording.findUnfinished();
    running_->timer.start(refreshInterval, [this] { tick(); });
    publish();
}

void AppController::stop()
{
    if (!running_) {
        return;
    }
    auto& r = *running_;
    r.timer.stop();
    r.pluginHost.cancelScan();
    r.storeChains();
    r.session.save();
    markRunning(r.store, r.log, true);
    running_.reset(); // closes the audio device, then editors and plugins
}

void AppController::quit()
{
    lifecycle_.quit();
}

void AppController::openAudioSettings()
{
    if (running_ && !structureLocked()) {
        running_->audio.openSettings();
    }
}

void AppController::retryAudioDevice()
{
    if (running_) {
        running_->audio.retry();
    }
}

void AppController::selectTrackInput(audio::InputSource input)
{
    if (!running_ || structureLocked()) {
        return;
    }
    running_->engine.setTrackInput(input);
    running_->changeSession([&](session::Session& s) { s.track.input = toText(input); });
    publish();
}

void AppController::setTrackGainDb(float gainDb)
{
    if (!running_) {
        return;
    }
    running_->engine.setTrackGain(audio::dbToGain(gainDb));
    running_->changeSession([&](session::Session& s) { s.track.gainDb = gainDb; });
    publish();
}

void AppController::setTrackMuted(bool muted)
{
    if (!running_) {
        return;
    }
    running_->changeSession([&](session::Session& s) { s.track.muted = muted; });
    running_->applyMutes();
    publish();
}

void AppController::setMonitorGainDb(float gainDb)
{
    if (!running_) {
        return;
    }
    running_->engine.setMonitorGain(audio::dbToGain(gainDb));
    running_->changeSession([&](session::Session& s) { s.monitor.gainDb = gainDb; });
    publish();
}

void AppController::selectMonitorOutputs(audio::OutputPair outputs)
{
    if (!running_) {
        return;
    }
    running_->engine.setMonitorOutputs(outputs);
    running_->changeSession([&](session::Session& s) {
        s.monitor.outputLeft = outputs.left;
        s.monitor.outputRight = outputs.right;
    });
    publish();
}

void AppController::dismissDirectMonitorHint()
{
    if (!running_) {
        return;
    }
    running_->settings.update([](session::Settings& s) { s.directMonitorHintDismissed = true; });
    running_->settings.save();
    publish();
}

void AppController::chooseBackingFile(std::string file)
{
    if (!running_ || structureLocked()) {
        return;
    }
    running_->backing.choose(pathFromText(file), 0.0);
    running_->storeBacking();
    publish();
}

void AppController::removeBacking()
{
    if (!running_ || structureLocked()) {
        return;
    }
    running_->backing.remove();
    running_->storeBacking();
    publish();
}

void AppController::togglePlayback()
{
    if (running_ && !structureLocked()) {
        running_->backing.togglePlayback();
        publish();
    }
}

void AppController::setPlayhead(double seconds)
{
    if (!running_ || structureLocked()) {
        return;
    }
    running_->backing.setPlayhead(seconds);
    running_->storeBacking();
    publish();
}

void AppController::setBackingGainDb(float gainDb)
{
    if (!running_) {
        return;
    }
    running_->engine.setTrackGain(audio::dbToGain(gainDb), audio::TrackId::Backing);
    running_->changeSession([&](session::Session& s) { s.backing.track.gainDb = gainDb; });
    publish();
}

void AppController::setBackingMuted(bool muted)
{
    if (!running_) {
        return;
    }
    running_->changeSession([&](session::Session& s) { s.backing.track.muted = muted; });
    running_->applyMutes();
    publish();
}

void AppController::showPluginsOf(audio::TrackId track)
{
    if (running_) {
        running_->shownTrack = track;
        publish();
    }
}

void AppController::scanPlugins()
{
    if (!running_ || running_->pluginHost.scanning()) {
        return;
    }
    auto& r = *running_;
    r.scanActive = true;
    r.scanProgress = {};
    r.pluginHost.scan(
        r.catalog.value().failedFiles,
        [this](const plugins::ScanProgress& progress) {
            running_->scanProgress = progress;
            publish();
        },
        [this](plugins::ScanResult result) {
            auto& s = *running_;
            s.scanActive = false;
            s.log.info("Plugin scan: {} found, {} failed{}", result.found.size(), result.failedFiles.size(),
                result.cancelled ? " (stopped)" : "");
            if (result.error) {
                s.log.error("Plugin scan failed ({}: {})", toString(result.error->code), result.error->message);
                s.pluginProblem = result.error;
            }
            s.catalog.update([&](plugins::PluginCatalog& c) { c.applyScan(result); });
            s.catalog.save();
            s.refreshBrowser();
            publish();
        });
    publish();
}

void AppController::cancelPluginScan()
{
    if (!running_) {
        return;
    }
    running_->pluginHost.cancelScan();
    running_->scanActive = false;
    publish();
}

void AppController::setPluginSearch(std::string text)
{
    if (!running_) {
        return;
    }
    running_->search = std::move(text);
    running_->refreshBrowser();
    publish();
}

void AppController::addPlugin(std::string id)
{
    if (!running_ || structureLocked()) {
        return;
    }
    auto& r = *running_;
    r.finishRestore();
    const auto* description = r.catalog.value().find(id);
    if (description == nullptr) {
        r.pluginProblem = Error{.code = ErrorCode::NotFound, .message = "Plugin not in the catalogue", .context = id};
    } else if (auto added = r.shownChain().add(*description); !added) {
        r.pluginProblem = std::move(added.error());
    } else {
        r.storeChains();
    }
    publish();
}

void AppController::addPluginFromFile(std::string file)
{
    if (!running_ || structureLocked() || running_->pluginHost.scanning()) {
        return;
    }
    auto& r = *running_;
    r.scanActive = true;
    r.scanProgress = {.done = 0, .total = 1, .current = file};
    r.pluginHost.scanFile(file, [this, file, track = r.shownTrack](plugins::ScanResult result) {
        auto& s = *running_;
        s.scanActive = false;
        s.finishRestore();
        s.catalog.update([&](plugins::PluginCatalog& c) { c.applyFileScan(file, result); });
        s.catalog.save();
        s.refreshBrowser();
        const auto effect =
            std::ranges::find_if(result.found, [](const plugins::PluginDescription& d) { return !d.instrument; });
        if (result.error) {
            s.pluginProblem = result.error;
        } else if (structureLocked()) {
            s.pluginProblem = Error{.code = ErrorCode::FailedPrecondition,
                .message = "A take is being recorded: add the plugin when it ends",
                .context = file};
        } else if (effect == result.found.end()) {
            s.pluginProblem = Error{.code = ErrorCode::InvalidArgument,
                .message = "No effect plugin could be loaded from the file",
                .context = file};
        } else if (auto added = s.chainOf(track).add(*effect); !added) {
            s.pluginProblem = std::move(added.error());
        } else {
            s.storeChains();
        }
        publish();
    });
    publish();
}

void AppController::removePlugin(std::size_t slot)
{
    if (!running_ || structureLocked()) {
        return;
    }
    running_->finishRestore();
    running_->shownChain().remove(slot);
    running_->storeChains();
    publish();
}

void AppController::movePlugin(std::size_t from, std::size_t to)
{
    if (!running_ || structureLocked()) {
        return;
    }
    running_->finishRestore();
    running_->shownChain().move(from, to);
    running_->storeChains();
    publish();
}

void AppController::setPluginBypassed(std::size_t slot, bool bypassed)
{
    if (!running_) {
        return;
    }
    running_->shownChain().setBypassed(slot, bypassed);
    running_->recordChains();
    publish();
}

void AppController::openPluginEditor(std::size_t slot)
{
    if (!running_) {
        return;
    }
    running_->finishRestore();
    auto* instance = running_->instanceAt(slot);
    if (instance == nullptr || !running_->shownChain().slots()[slot].hasEditor) {
        return;
    }
    running_->pluginHost.openEditor(*instance, [this] {
        if (running_) {
            running_->storeChains(); // capture when an editor closes
            publish();
        }
    });
    publish();
}

void AppController::closePluginEditor(std::size_t slot)
{
    if (!running_) {
        return;
    }
    if (auto* instance = running_->instanceAt(slot); instance != nullptr) {
        running_->pluginHost.closeEditor(*instance);
        running_->storeChains();
    }
    publish();
}

void AppController::dismissPluginProblem()
{
    if (running_) {
        running_->pluginProblem.reset();
        publish();
    }
}

void AppController::dismissSafeMode()
{
    if (running_) {
        running_->safeMode = false;
        publish();
    }
}

void AppController::openCameraPicker()
{
    if (running_ && !structureLocked()) {
        running_->camera.openPicker();
        publish();
    }
}

void AppController::selectCamera(std::string id)
{
    if (running_) {
        running_->camera.selectCamera(id);
        publish();
    }
}

void AppController::chooseCameraMode(video::CameraMode mode)
{
    if (running_ && !structureLocked()) {
        running_->camera.chooseMode(mode);
        publish();
    }
}

void AppController::cancelCameraPicker()
{
    if (running_) {
        running_->camera.cancelPicker();
        publish();
    }
}

void AppController::retryCamera()
{
    if (running_ && !structureLocked()) {
        running_->camera.retry();
        publish();
    }
}

void AppController::turnOffCamera()
{
    if (running_ && !structureLocked()) {
        running_->camera.turnOff();
        publish();
    }
}

AppState AppController::state() const
{
    if (!running_) {
        return {};
    }
    const auto& r = *running_;
    const auto& session = r.session.value();
    AppState state{.audio = r.audio.state(),
        .track = {.input = inputFromText(session.track.input),
            .gainDb = session.track.gainDb,
            .muted = session.track.muted,
            .meterLeft = r.trackMeter.leftReading,
            .meterRight = r.trackMeter.rightReading,
            .plugins = r.slotViews(r.chain),
            .pluginLatencyFrames = r.chain.latencyFrames()},
        .backing = r.backing.state(),
        .monitor = {.gainDb = session.monitor.gainDb,
            .outputs = {.left = session.monitor.outputLeft, .right = session.monitor.outputRight}},
        .showDirectMonitorHint = !r.settings.value().directMonitorHintDismissed,
        .resetDocuments = {},
        .pluginBrowser = {},
        .pluginTrack = r.shownTrack,
        .pluginProblem = std::nullopt,
        .safeMode = false,
        .camera = {},
        .recording = r.recording.state()};
    if (r.settings.loadResult().problem) {
        state.resetDocuments.push_back(r.settings.loadResult().backupName);
    }
    if (r.session.loadResult().problem) {
        state.resetDocuments.push_back(r.session.loadResult().backupName);
    }
    if (r.catalog.loadResult().problem) {
        state.resetDocuments.push_back(r.catalog.loadResult().backupName);
    }
    state.backing.gainDb = session.backing.track.gainDb;
    state.backing.muted = session.backing.track.muted;
    state.backing.meterLeft = r.backingMeter.leftReading;
    state.backing.meterRight = r.backingMeter.rightReading;
    state.backing.plugins = r.slotViews(r.backingChain);
    if (r.countdownTicks > 0) {
        const std::chrono::duration<double> left = r.countdownTicks * refreshInterval;
        state.recording.countdownLeft = static_cast<int>(std::ceil(left.count()));
    }
    const auto& catalog = r.catalog.value();
    state.pluginBrowser = {.scanning = r.scanActive,
        .scanDone = r.scanProgress.done,
        .scanTotal = r.scanProgress.total,
        .scanCurrent = r.scanProgress.current,
        .search = r.search,
        .results = r.results,
        .knownCount = r.knownPlugins,
        .failedCount = catalog.failedFiles.size()};
    state.pluginProblem = r.pluginProblem;
    state.safeMode = r.safeMode;
    state.camera = r.camera.state();
    return state;
}

bool AppController::structureLocked() const
{
    return running_ && running_->recording.recording();
}

void AppController::audioChanged()
{
    auto& r = *running_;
    if (r.recording.recording() && r.audio.state().setup != r.takeDevice) {
        r.recording.audioInterrupted(r.audio.state().setup ? "its settings changed" : "it was disconnected");
    }
    publish();
}

void AppController::toggleRecording()
{
    if (!running_) {
        return;
    }
    auto& r = *running_;
    if (r.recording.recording()) {
        r.recording.stop();
    } else if (r.countdownTicks > 0) {
        r.countdownTicks = 0;
    } else if (r.canStartTake()) {
        r.countdownTicks = ticksFor(r.settings.value().recording.countdownSeconds);
        if (r.countdownTicks == 0) {
            startTake();
        }
    }
    publish();
}

void AppController::startTake()
{
    auto& r = *running_;
    if (const auto& setup = r.audio.state().setup) {
        r.finishRestore();
        r.takeDevice = setup;
        r.recording.start(r.takeSetup(*setup));
    }
}

void AppController::setCountdownSeconds(int seconds)
{
    if (!running_) {
        return;
    }
    running_->settings.update(
        [&](session::Settings& s) { s.recording.countdownSeconds = std::clamp(seconds, 0, maxCountdownSeconds); });
    running_->settings.save();
    publish();
}

void AppController::cancelFinalize()
{
    if (running_) {
        running_->recording.cancelFinalize();
    }
}

void AppController::dismissRecordingProblem()
{
    if (running_) {
        running_->recording.dismissProblem();
        publish();
    }
}

void AppController::finalizeUnfinishedTake()
{
    if (running_) {
        running_->recording.finalizeUnfinished();
        publish();
    }
}

void AppController::keepUnfinishedTake()
{
    if (running_) {
        running_->recording.keepUnfinished();
        publish();
    }
}

void AppController::setTakesFolder(std::string folder)
{
    if (!running_) {
        return;
    }
    running_->settings.update([&](session::Settings& s) { s.recording.takesFolder = std::move(folder); });
    running_->settings.save();
    publish();
}

void AppController::setInstrumentOffsetMs(double milliseconds)
{
    if (!running_ || !std::isfinite(milliseconds)) {
        return;
    }
    running_->settings.update([&](session::Settings& s) {
        s.recording.instrumentOffsetMs = std::clamp(milliseconds, -maxSyncOffsetMs, maxSyncOffsetMs);
    });
    running_->settings.save();
    publish();
}

void AppController::setCameraOffsetMs(double milliseconds)
{
    if (!running_ || !running_->settings.value().camera || !std::isfinite(milliseconds)) {
        return;
    }
    running_->settings.update([&](session::Settings& s) {
        s.recording.setCameraOffsetMs(s.camera->id, std::clamp(milliseconds, -maxSyncOffsetMs, maxSyncOffsetMs));
    });
    running_->settings.save();
    publish();
}

void AppController::tick()
{
    if (!running_) {
        return;
    }
    auto& r = *running_;
    constexpr double elapsed = std::chrono::duration<double>(refreshInterval).count();
    r.trackMeter.update(r.engine.takeTrackPeaks(), elapsed);
    r.backingMeter.update(r.engine.takeTrackPeaks(audio::TrackId::Backing), elapsed);
    r.audio.refreshTelemetry();
    r.camera.poll();
    r.recording.poll(r.audio.state().telemetry);
    r.backing.poll();
    if (!r.pluginsHeard) {
        ++r.pluginTicks;
        if (r.pluginTicks >= pluginStartTicks) {
            r.finishRestore();
        }
    }
    r.chain.collect();
    if (r.countdownTicks > 0) {
        if (!r.canStartTake()) {
            r.countdownTicks = 0; // the audio device went away, or another song is loading
        } else if (--r.countdownTicks == 0) {
            startTake();
        }
    }
    if (++r.captureTicks >= stateCaptureTicks && !r.recording.recording()) { // every 60 s while stopped
        r.captureTicks = 0;
        const bool instrumentChanged = r.chain.captureStates();
        if (r.backingChain.captureStates() || instrumentChanged) {
            r.recordChains();
        }
    }
    if (r.session.unsaved() && ++r.quietTicks >= sessionSaveDelayTicks) {
        r.session.save();
    }
    publish();
}

void AppController::publish()
{
    if (running_) {
        running_->observer.show(state());
    }
}

} // namespace gc::application
