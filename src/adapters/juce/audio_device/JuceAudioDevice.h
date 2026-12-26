// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/ports/AudioCallback.h"
#include "core/audio/ports/AudioDevice.h"
#include "core/audio/ports/AudioDeviceListener.h"

#include <juce_audio_devices/juce_audio_devices.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <atomic>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gc::adapters {

/// `AudioDevice` on JUCE's `AudioDeviceManager`: ASIO and WASAPI on Windows, ALSA and JACK on Linux.
///
/// JUCE switches to the system default device by itself when the open device disappears. For a guitarist that
/// can mean the laptop microphone monitored on its speakers, so any device change the user did not make in
/// the settings dialog is reported as a lost device instead, and audio stays off until the user decides.
class JuceAudioDevice final : public audio::AudioDevice, private ::juce::ChangeListener, private ::juce::Timer {
public:
    JuceAudioDevice();
    JuceAudioDevice(const JuceAudioDevice&) = delete;
    JuceAudioDevice& operator=(const JuceAudioDevice&) = delete;
    JuceAudioDevice(JuceAudioDevice&&) = delete;
    JuceAudioDevice& operator=(JuceAudioDevice&&) = delete;
    ~JuceAudioDevice() override;

    Expected<void> open(std::string_view savedState, audio::AudioCallback& callback) override;
    void close() override;
    [[nodiscard]] std::optional<audio::DeviceSetup> setup() const override;
    [[nodiscard]] std::string savedState() const override;
    [[nodiscard]] audio::DeviceTelemetry telemetry() const override;
    void showSettings() override;
    void setListener(audio::AudioDeviceListener* listener) override;

private:
    /// Forwards JUCE's device callbacks to the core `AudioCallback`. Runs on the device's threads.
    class Bridge final : public ::juce::AudioIODeviceCallback {
    public:
        void setTarget(audio::AudioCallback* target) noexcept { target_ = target; }

        void audioDeviceAboutToStart(::juce::AudioIODevice* device) override;
        void audioDeviceIOCallbackWithContext(const float* const* inputs, int numInputs, float* const* outputs,
            int numOutputs, int numSamples, const ::juce::AudioIODeviceCallbackContext& context) override;
        void audioDeviceStopped() override;
        void audioDeviceError(const ::juce::String& message) override;

        /// True once after the driver reported an error; main thread.
        [[nodiscard]] bool takeError() noexcept { return error_.exchange(false, std::memory_order_relaxed); }

    private:
        audio::AudioCallback* target_{nullptr}; // set while no device runs (before addAudioCallback)
        std::size_t maxFrames_{0};
        std::vector<const float*> inputChunk_; // sized in audioDeviceAboutToStart
        std::vector<float*> outputChunk_;
        std::atomic<bool> error_{false};
    };

    void changeListenerCallback(::juce::ChangeBroadcaster* source) override;
    void timerCallback() override;
    void lose(std::string_view reason);
    [[nodiscard]] bool settingsOpen() const { return settingsDialog_ != nullptr; }

    ::juce::AudioDeviceManager manager_;
    Bridge bridge_;
    bool running_{false};
    std::string
        openedDevice_; // type + name of the device the user chose (empty: none), to tell user changes from JUCE's
    audio::AudioDeviceListener* listener_{nullptr};
    ::juce::Component::SafePointer<::juce::DialogWindow> settingsDialog_;
};

} // namespace gc::adapters
