// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/audio_device/JuceAudioDevice.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>

namespace gc::adapters {

namespace {

// Channels enabled on a device opened without saved state; the user picks others in the settings dialog.
constexpr int defaultInputChannels = 2;
constexpr int defaultOutputChannels = 2;
// Most channels the settings dialog offers.
constexpr int maxSelectableChannels = 64;
// How often a driver error reported from the device thread is checked.
constexpr int errorPollMs = 250;
constexpr int settingsWidth = 560;
constexpr int settingsHeight = 520;

std::string identity(::juce::AudioIODevice& device)
{
    return (device.getTypeName() + "/" + device.getName()).toStdString();
}

std::vector<std::string> activeNames(const ::juce::StringArray& names, const ::juce::BigInteger& active)
{
    std::vector<std::string> result;
    for (int i = 0; i < names.size(); ++i) {
        if (active[i]) {
            result.push_back(names[i].toStdString());
        }
    }
    return result;
}

/// The device a saved state names (output first: it is what the user hears), for messages.
std::string deviceNameIn(const ::juce::XmlElement* state)
{
    if (state == nullptr) {
        return "default device";
    }
    for (const auto* attribute : {"audioDeviceName", "audioOutputDeviceName", "audioInputDeviceName"}) {
        if (const auto& name = state->getStringAttribute(attribute); name.isNotEmpty()) {
            return name.toStdString();
        }
    }
    return "default device";
}

std::size_t toSize(int value)
{
    return static_cast<std::size_t>(std::max(value, 0));
}

/// `channel` advanced by `frames` samples; a missing channel stays missing.
template <typename Sample>
Sample* advance(Sample* channel, std::size_t frames) noexcept
{
    // Pointer arithmetic is the device's own buffer layout: JUCE hands out raw channel pointers.
    return channel == nullptr ? nullptr : channel + frames; // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
}

} // namespace

void JuceAudioDevice::Bridge::audioDeviceAboutToStart(::juce::AudioIODevice* device)
{
    const auto inputs = toSize(device->getActiveInputChannels().countNumberOfSetBits());
    const auto outputs = toSize(device->getActiveOutputChannels().countNumberOfSetBits());
    maxFrames_ = toSize(device->getCurrentBufferSizeSamples());
    inputChunk_.assign(inputs, nullptr);
    outputChunk_.assign(outputs, nullptr);
    if (target_ != nullptr) {
        target_->prepare(audio::DeviceFormat{.sampleRate = device->getCurrentSampleRate(),
            .maxBlockFrames = maxFrames_,
            .inputChannels = inputs,
            .outputChannels = outputs});
    }
}

void JuceAudioDevice::Bridge::audioDeviceIOCallbackWithContext(const float* const* inputs, int numInputs,
    float* const* outputs, int numOutputs, int numSamples, const ::juce::AudioIODeviceCallbackContext& /*context*/)
{
    // Real-time: no allocation, locks or logging below. JUCE's AudioDeviceManager calls
    // this under its callback lock, which the main thread takes only to add or remove callbacks.
    const ::juce::ScopedNoDenormals noDenormals;
    const auto inputCount = std::min(toSize(numInputs), inputChunk_.size());
    const auto outputCount = std::min(toSize(numOutputs), outputChunk_.size());
    const auto frames = toSize(numSamples);
    if (target_ == nullptr || maxFrames_ == 0) {
        for (auto* const output : std::span{outputs, toSize(numOutputs)}) {
            std::fill_n(output, frames, 0.0F);
        }
        return;
    }
    // The host clock shared with camera arrival stamps (VideoCapture::steadyNanoseconds); JUCE's host time is optional
    // per device.
    const auto hostTimeNs =
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
            .count();
    const std::span inputPointers{inputs, inputCount};
    const std::span outputPointers{outputs, outputCount};
    // JUCE allows a block larger than the buffer size the engine was prepared for: process it in pieces.
    for (std::size_t done = 0; done < frames; done += maxFrames_) {
        const auto chunk = std::min(maxFrames_, frames - done);
        std::ranges::transform(inputPointers, inputChunk_.begin(), [done](const float* p) { return advance(p, done); });
        std::ranges::transform(outputPointers, outputChunk_.begin(), [done](float* p) { return advance(p, done); });
        target_->process(audio::AudioIo{.inputs = std::span{inputChunk_}.first(inputCount),
            .outputs = std::span{outputChunk_}.first(outputCount),
            .frames = chunk,
            .hostTimeNs = static_cast<std::int64_t>(hostTimeNs)});
    }
    // Outputs beyond the ones the engine was prepared for stay silent.
    for (auto* const output : std::span{outputs, toSize(numOutputs)}.subspan(outputCount)) {
        std::fill_n(output, frames, 0.0F);
    }
}

void JuceAudioDevice::Bridge::audioDeviceStopped()
{
    if (target_ != nullptr) {
        target_->release();
    }
    maxFrames_ = 0;
}

void JuceAudioDevice::Bridge::audioDeviceError(const ::juce::String& /*message*/)
{
    // May arrive on the audio thread: only a flag, read by the main thread's timer.
    error_.store(true, std::memory_order_relaxed);
}

JuceAudioDevice::JuceAudioDevice()
{
    manager_.addChangeListener(this);
}

JuceAudioDevice::~JuceAudioDevice()
{
    stopTimer();
    if (settingsDialog_ != nullptr) {
        // The dialog shows manager_, which dies with this object; JUCE would otherwise delete it only when closed.
        delete settingsDialog_.getComponent(); // NOLINT(cppcoreguidelines-owning-memory)
    }
    close();
    manager_.removeChangeListener(this);
}

Expected<void> JuceAudioDevice::open(std::string_view savedState, audio::AudioCallback& callback)
{
    close();
    const auto state = savedState.empty()
        ? nullptr
        : ::juce::parseXML(::juce::String::fromUTF8(savedState.data(), static_cast<int>(savedState.size())));
    // No fallback to the default device: opening another device than the one chosen is the user's decision.
    const auto error = manager_.initialise(defaultInputChannels, defaultOutputChannels, state.get(), false);
    if (error.isNotEmpty()) {
        manager_.closeAudioDevice();
        return std::unexpected(Error{
            .code = ErrorCode::Unavailable, .message = error.toStdString(), .context = deviceNameIn(state.get())});
    }
    // No device at all (none chosen, or none on this computer) is not an error: setup() says so, and a device
    // picked later in the settings dialog starts the callback.
    auto* device = manager_.getCurrentAudioDevice();
    openedDevice_ = device != nullptr ? identity(*device) : std::string{};
    bridge_.setTarget(&callback);
    manager_.addAudioCallback(&bridge_);
    running_ = true;
    startTimer(errorPollMs);
    return {};
}

void JuceAudioDevice::close()
{
    stopTimer();
    if (running_) {
        manager_.removeAudioCallback(&bridge_); // calls audioDeviceStopped → release
        running_ = false;
    }
    bridge_.setTarget(nullptr);
    manager_.closeAudioDevice();
}

std::optional<audio::DeviceSetup> JuceAudioDevice::setup() const
{
    auto* device = manager_.getCurrentAudioDevice();
    if (!running_ || device == nullptr) {
        return std::nullopt;
    }
    return audio::DeviceSetup{.driver = device->getTypeName().toStdString(),
        .device = device->getName().toStdString(),
        .sampleRate = device->getCurrentSampleRate(),
        .bufferFrames = toSize(device->getCurrentBufferSizeSamples()),
        .inputNames = activeNames(device->getInputChannelNames(), device->getActiveInputChannels()),
        .outputNames = activeNames(device->getOutputChannelNames(), device->getActiveOutputChannels()),
        .inputLatencyFrames = toSize(device->getInputLatencyInSamples()),
        .outputLatencyFrames = toSize(device->getOutputLatencyInSamples())};
}

std::string JuceAudioDevice::savedState() const
{
    const auto state = manager_.createStateXml();
    if (state == nullptr) {
        return {};
    }
    return state->toString(::juce::XmlElement::TextFormat{}.singleLine().withoutHeader()).toStdString();
}

audio::DeviceTelemetry JuceAudioDevice::telemetry() const
{
    auto* device = manager_.getCurrentAudioDevice();
    return audio::DeviceTelemetry{
        .cpuLoad = running_ ? manager_.getCpuUsage() : 0.0, .xruns = device != nullptr ? device->getXRunCount() : -1};
}

void JuceAudioDevice::showSettings()
{
    if (settingsDialog_ != nullptr) {
        settingsDialog_->toFront(true);
        return;
    }
    auto selector = std::make_unique<::juce::AudioDeviceSelectorComponent>(
        manager_, 0, maxSelectableChannels, 0, maxSelectableChannels, false, false, false, false);
    selector->setSize(settingsWidth, settingsHeight);
    selector->setTitle("Audio device settings");

    ::juce::DialogWindow::LaunchOptions options;
    options.dialogTitle = "Audio settings";
    // The app's look and feel decides the background (JUCE's default is light grey).
    options.dialogBackgroundColour = selector->findColour(::juce::ResizableWindow::backgroundColourId);
    options.content.setOwned(selector.release());
    options.componentToCentreAround = ::juce::TopLevelWindow::getActiveTopLevelWindow();
    options.escapeKeyTriggersCloseButton = true;
    options.useNativeTitleBar = true;
    options.resizable = true;
    settingsDialog_ = options.launchAsync();
}

void JuceAudioDevice::setListener(audio::AudioDeviceListener* listener)
{
    listener_ = listener;
}

void JuceAudioDevice::changeListenerCallback(::juce::ChangeBroadcaster* /*source*/)
{
    auto* device = manager_.getCurrentAudioDevice();
    if (settingsOpen()) {
        // The user is choosing: whatever is open now is their choice (or no device at all).
        openedDevice_ = device != nullptr ? identity(*device) : std::string{};
        if (device != nullptr) {
            if (!running_) {
                // Reopened from the dialog after a loss: the engine target is still the last one opened.
                manager_.addAudioCallback(&bridge_);
                running_ = true;
                startTimer(errorPollMs);
            }
        }
    } else if (running_ && !openedDevice_.empty() && (device == nullptr || identity(*device) != openedDevice_)) {
        lose("the device disappeared");
        return;
    } else if (!running_) {
        return;
    }
    if (listener_ != nullptr) {
        listener_->onSetupChanged();
    }
}

void JuceAudioDevice::timerCallback()
{
    if (bridge_.takeError()) {
        lose("the driver reported an error");
    }
}

void JuceAudioDevice::lose(std::string_view reason)
{
    stopTimer();
    manager_.removeAudioCallback(&bridge_);
    running_ = false;
    manager_.closeAudioDevice();
    if (listener_ != nullptr) {
        listener_->onDeviceLost(reason);
    }
}

} // namespace gc::adapters
