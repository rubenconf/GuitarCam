// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/ports/AudioDevice.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gc::test {

/// In-memory `AudioDevice`: the test drives the callback block by block with buffers prepared at `open`
/// (so `runBlock` itself never allocates, and allocation-guard tests measure only the callback).
class FakeAudioDevice final : public audio::AudioDevice {
public:
    /// Value written to every output sample before each block, to see what the callback leaves there.
    static constexpr float untouchedOutput = 1.0F;

    explicit FakeAudioDevice(audio::DeviceFormat format)
        : format_{format}
    {}

    Expected<void> open(std::string_view savedState, audio::AudioCallback& callback) override
    {
        if (openError_) {
            Error error = *openError_;
            openError_.reset();
            return std::unexpected(std::move(error));
        }
        ++opens_;
        savedState_ = savedState;
        inputs_.assign(format_.inputChannels, std::vector<float>(format_.maxBlockFrames, 0.0F));
        outputs_.assign(format_.outputChannels, std::vector<float>(format_.maxBlockFrames, 0.0F));
        inputPointers_.clear();
        outputPointers_.clear();
        for (const auto& channel : inputs_) {
            inputPointers_.push_back(channel.data());
        }
        for (auto& channel : outputs_) {
            outputPointers_.push_back(channel.data());
        }
        callback_ = &callback;
        callback_->prepare(format_);
        ++prepares_;
        return {};
    }

    void close() override
    {
        if (callback_ != nullptr) {
            callback_->release();
            callback_ = nullptr;
            ++releases_;
        }
    }

    [[nodiscard]] std::optional<audio::DeviceSetup> setup() const override
    {
        if (callback_ == nullptr) {
            return std::nullopt;
        }
        return audio::DeviceSetup{.driver = "Fake",
            .device = deviceName_,
            .sampleRate = format_.sampleRate,
            .bufferFrames = format_.maxBlockFrames,
            .inputNames = std::vector<std::string>(format_.inputChannels, "In"),
            .outputNames = std::vector<std::string>(format_.outputChannels, "Out"),
            .inputLatencyFrames = 0,
            .outputLatencyFrames = 0};
    }

    [[nodiscard]] std::string savedState() const override { return savedState_; }
    [[nodiscard]] audio::DeviceTelemetry telemetry() const override { return load_; }
    void showSettings() override { ++settingsShown_; }
    void setListener(audio::AudioDeviceListener* listener) override { listener_ = listener; }

    /// Runs one block of `frames` (at most the format's maximum) through the open callback.
    void runBlock(std::size_t frames, std::int64_t hostTimeNs = 0)
    {
        for (auto& channel : outputs_) {
            std::ranges::fill(channel, untouchedOutput);
        }
        callback_->process(audio::AudioIo{
            .inputs = inputPointers_, .outputs = outputPointers_, .frames = frames, .hostTimeNs = hostTimeNs});
    }

    [[nodiscard]] std::span<float> input(std::size_t channel) { return inputs_.at(channel); }
    [[nodiscard]] std::span<const float> output(std::size_t channel) const { return outputs_.at(channel); }

    void failNextOpen(Error error) { openError_ = std::move(error); }
    void loseDevice(std::string_view reason)
    {
        close();
        if (listener_ != nullptr) {
            listener_->onDeviceLost(reason);
        }
    }

    void setLoad(audio::DeviceTelemetry load) { load_ = load; }

    /// Simulates the device restarting with another rate or block size.
    void changeFormat(audio::DeviceFormat format)
    {
        auto* const callback = callback_;
        close();
        format_ = format;
        [[maybe_unused]] const auto opened = open(savedState_, *callback);
        if (listener_ != nullptr) {
            listener_->onSetupChanged();
        }
    }

    /// Simulates the user choosing another device in the settings dialog.
    void chooseDevice(std::string name, std::string savedState)
    {
        deviceName_ = std::move(name);
        savedState_ = std::move(savedState);
        if (listener_ != nullptr) {
            listener_->onSetupChanged();
        }
    }

    [[nodiscard]] int settingsShown() const { return settingsShown_; }
    [[nodiscard]] int opens() const { return opens_; }
    [[nodiscard]] int prepares() const { return prepares_; }
    [[nodiscard]] int releases() const { return releases_; }
    [[nodiscard]] bool isOpen() const { return callback_ != nullptr; }
    [[nodiscard]] audio::AudioDeviceListener* listener() const { return listener_; }

private:
    audio::DeviceFormat format_;
    audio::AudioCallback* callback_{nullptr};
    audio::DeviceTelemetry load_;
    audio::AudioDeviceListener* listener_{nullptr};
    std::optional<Error> openError_;
    std::string savedState_;
    std::vector<std::vector<float>> inputs_;
    std::vector<std::vector<float>> outputs_;
    std::vector<const float*> inputPointers_;
    std::vector<float*> outputPointers_;
    std::string deviceName_{"Fake device"};
    int settingsShown_{0};
    int opens_{0};
    int prepares_{0};
    int releases_{0};
};

} // namespace gc::test
