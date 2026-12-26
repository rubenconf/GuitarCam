// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/plugins/ports/PluginInstance.h"
#include "support/FakeProcessor.h"

#include <cstddef>
#include <span>
#include <utility>
#include <vector>

namespace gc::test {

/// A plugin that halves its input, reports `latency` frames once prepared, and keeps its state as opaque bytes.
class FakePluginInstance final : public plugins::PluginInstance {
public:
    explicit FakePluginInstance(
        plugins::PluginDescription description = {}, std::size_t channels = 2, std::size_t latency = 64)
        : description_{std::move(description)}
        , processor_{channels, 0.5F}
        , latency_{latency}
    {}

    [[nodiscard]] std::size_t channels() const noexcept override { return processor_.channels(); }
    void prepare(double sampleRate, std::size_t maxFrames) override
    {
        processor_.prepare(sampleRate, maxFrames);
        prepared_ = true;
    }
    void process(std::span<float* const> channels, std::size_t frames) noexcept override
    {
        processor_.process(channels, frames);
    }
    void release() override
    {
        processor_.release();
        prepared_ = false;
    }

    [[nodiscard]] const plugins::PluginDescription& description() const noexcept override { return description_; }
    [[nodiscard]] std::size_t latencyFrames() const override { return prepared_ ? latency_ : 0; }
    [[nodiscard]] std::vector<std::byte> state() override { return state_; }
    void restoreState(std::span<const std::byte> state) override { state_.assign(state.begin(), state.end()); }
    [[nodiscard]] bool hasEditor() const override
    {
        ++editorQuestions_;
        return true;
    }

    [[nodiscard]] const FakeProcessor& processor() const { return processor_; }
    /// Times `hasEditor` was called: a real plugin builds an editor to answer.
    [[nodiscard]] int editorQuestions() const { return editorQuestions_; }

private:
    plugins::PluginDescription description_;
    FakeProcessor processor_;
    std::size_t latency_;
    bool prepared_{false};
    mutable int editorQuestions_{0};
    std::vector<std::byte> state_{std::byte{1}, std::byte{2}, std::byte{3}};
};

} // namespace gc::test
