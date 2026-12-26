// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/ports/AppActions.h"

#include <cmath>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace gc::test {

/// `AppActions` that records each intent as text ("removePlugin 2") and can react to one (`onIntent`), the way the
/// controller publishes a new state while the click is still running.
class RecordingActions final : public application::AppActions {
public:
    std::vector<std::string> intents;
    std::function<void(const std::string&)> onIntent;

    void quit() override { record("quit"); }
    void openAudioSettings() override { record("openAudioSettings"); }
    void retryAudioDevice() override { record("retryAudioDevice"); }
    void selectTrackInput(audio::InputSource /*input*/) override { record("selectTrackInput"); }
    void setTrackGainDb(float /*gainDb*/) override { record("setTrackGainDb"); }
    void setTrackMuted(bool muted) override { record("setTrackMuted " + std::to_string(static_cast<int>(muted))); }
    void setMonitorGainDb(float /*gainDb*/) override { record("setMonitorGainDb"); }
    void selectMonitorOutputs(audio::OutputPair /*outputs*/) override { record("selectMonitorOutputs"); }
    void dismissDirectMonitorHint() override { record("dismissDirectMonitorHint"); }
    void chooseBackingFile(std::string file) override { record("chooseBackingFile " + file); }
    void removeBacking() override { record("removeBacking"); }
    void togglePlayback() override { record("togglePlayback"); }
    void setPlayhead(double seconds) override { record("setPlayhead " + std::to_string(std::lround(seconds))); }
    void setBackingGainDb(float /*gainDb*/) override { record("setBackingGainDb"); }
    void setBackingMuted(bool muted) override { record("setBackingMuted " + std::to_string(static_cast<int>(muted))); }
    void showPluginsOf(audio::TrackId track) override
    {
        record(track == audio::TrackId::Backing ? "showPluginsOf backing" : "showPluginsOf instrument");
    }
    void scanPlugins() override { record("scanPlugins"); }
    void cancelPluginScan() override { record("cancelPluginScan"); }
    void setPluginSearch(std::string text) override { record("setPluginSearch " + text); }
    void addPlugin(std::string id) override { record("addPlugin " + id); }
    void addPluginFromFile(std::string file) override { record("addPluginFromFile " + file); }
    void removePlugin(std::size_t slot) override { record("removePlugin " + std::to_string(slot)); }
    void movePlugin(std::size_t from, std::size_t to) override
    {
        record("movePlugin " + std::to_string(from) + " " + std::to_string(to));
    }
    void setPluginBypassed(std::size_t slot, bool bypassed) override
    {
        record("setPluginBypassed " + std::to_string(slot) + " " + std::to_string(static_cast<int>(bypassed)));
    }
    void openPluginEditor(std::size_t slot) override { record("openPluginEditor " + std::to_string(slot)); }
    void closePluginEditor(std::size_t slot) override { record("closePluginEditor " + std::to_string(slot)); }
    void dismissPluginProblem() override { record("dismissPluginProblem"); }
    void dismissSafeMode() override { record("dismissSafeMode"); }
    void openCameraPicker() override { record("openCameraPicker"); }
    void selectCamera(std::string id) override { record("selectCamera " + id); }
    void chooseCameraMode(gc::video::CameraMode mode) override
    {
        record("chooseCameraMode " + std::to_string(mode.width) + "x" + std::to_string(mode.height) + " " +
            mode.formatName);
    }
    void cancelCameraPicker() override { record("cancelCameraPicker"); }
    void retryCamera() override { record("retryCamera"); }
    void turnOffCamera() override { record("turnOffCamera"); }
    void toggleRecording() override { record("toggleRecording"); }
    void setTakesFolder(std::string folder) override { record("setTakesFolder " + folder); }
    void setCountdownSeconds(int seconds) override { record("setCountdownSeconds " + std::to_string(seconds)); }
    void cancelFinalize() override { record("cancelFinalize"); }
    void dismissRecordingProblem() override { record("dismissRecordingProblem"); }
    void finalizeUnfinishedTake() override { record("finalizeUnfinishedTake"); }
    void keepUnfinishedTake() override { record("keepUnfinishedTake"); }
    void setInstrumentOffsetMs(double /*milliseconds*/) override { record("setInstrumentOffsetMs"); }
    void setCameraOffsetMs(double /*milliseconds*/) override { record("setCameraOffsetMs"); }

private:
    void record(const std::string& intent)
    {
        intents.push_back(intent);
        if (onIntent) {
            onIntent(intent);
        }
    }
};

} // namespace gc::test
