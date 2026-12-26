// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/AudioDeviceController.h"

#include <string>
#include <utility>

namespace gc::application {

AudioDeviceController::AudioDeviceController(audio::AudioDevice& device, audio::AudioCallback& engine,
    StoredDocument<session::Settings>& settings, Log& log, std::function<void()> onStateChanged)
    : device_(device)
    , engine_(engine)
    , settings_(settings)
    , log_(log)
    , onStateChanged_(std::move(onStateChanged))
{
    device_.setListener(this);
}

AudioDeviceController::~AudioDeviceController()
{
    device_.setListener(nullptr);
    device_.close();
}

void AudioDeviceController::start()
{
    open();
}

void AudioDeviceController::retry()
{
    if (state_.status != AudioDeviceStatus::Running) {
        open();
    }
}

void AudioDeviceController::openSettings()
{
    device_.showSettings();
}

void AudioDeviceController::onSetupChanged()
{
    // The new choice is the user's (settings dialog) or the driver's (e.g. its own control panel): remember it.
    const auto savedState = device_.savedState();
    settings_.update([&](session::Settings& settings) { settings.audioDeviceState = savedState; });
    settings_.save();

    auto setup = device_.setup();
    if (!setup) {
        log_.info("Audio device: none selected");
        setState(AudioDeviceStatus::NoDevice, std::nullopt, {});
        return;
    }
    logIfNew(*setup);
    setState(AudioDeviceStatus::Running, std::move(setup), {});
}

void AudioDeviceController::refreshTelemetry()
{
    state_.telemetry = state_.status == AudioDeviceStatus::Running ? device_.telemetry() : audio::DeviceTelemetry{};
}

void AudioDeviceController::onDeviceLost(std::string_view reason)
{
    const auto name = state_.setup ? state_.setup->device : state_.deviceName;
    log_.warn("Audio device '{}' lost: {}", name, reason);
    lastLogged_.reset();
    setState(AudioDeviceStatus::Lost, std::nullopt, name);
}

void AudioDeviceController::open()
{
    if (auto opened = device_.open(settings_.value().audioDeviceState, engine_); !opened) {
        const auto& error = opened.error();
        log_.warn("Audio device '{}' not opened ({}: {})", error.context, toString(error.code), error.message);
        setState(AudioDeviceStatus::Unavailable, std::nullopt, error.context);
        return;
    }
    auto setup = device_.setup();
    if (!setup) {
        setState(AudioDeviceStatus::NoDevice, std::nullopt, {});
        return;
    }
    logIfNew(*setup);
    setState(AudioDeviceStatus::Running, std::move(setup), {});
}

void AudioDeviceController::setState(
    AudioDeviceStatus status, std::optional<audio::DeviceSetup> setup, std::string deviceName)
{
    state_ = AudioState{.status = status,
        .setup = std::move(setup),
        .deviceName = std::move(deviceName),
        .telemetry = status == AudioDeviceStatus::Running ? device_.telemetry() : audio::DeviceTelemetry{}};
    if (onStateChanged_) {
        onStateChanged_();
    }
}

void AudioDeviceController::logIfNew(const audio::DeviceSetup& setup)
{
    if (lastLogged_ == setup) {
        return;
    }
    log_.info("Audio device: {} '{}', {} Hz, {} samples, {} in / {} out, latency {} in / {} out samples", setup.driver,
        setup.device, setup.sampleRate, setup.bufferFrames, setup.inputNames.size(), setup.outputNames.size(),
        setup.inputLatencyFrames, setup.outputLatencyFrames);
    lastLogged_ = setup;
}

} // namespace gc::application
