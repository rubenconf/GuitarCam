// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/ports/Processor.h"

#include <cstddef>
#include <span>

namespace gc::test {

/// A processor that multiplies every channel by `gain` and
/// counts its prepare/release calls.
class FakeProcessor : public audio::Processor {
public:
    explicit FakeProcessor(std::size_t channels = 2, float gain = 2.0F)
        : channels_{channels}
        , gain_{gain}
    {}

    [[nodiscard]] std::size_t channels() const noexcept override { return channels_; }

    void prepare(double sampleRate, std::size_t maxFrames) override
    {
        ++prepares_;
        sampleRate_ = sampleRate;
        maxFrames_ = maxFrames;
    }

    void process(std::span<float* const> channels, std::size_t frames) noexcept override
    {
        for (float* const channel : channels) {
            for (float& sample : std::span{channel, frames}) {
                sample *= gain_;
            }
        }
        ++blocks_;
    }

    void release() override { ++releases_; }

    [[nodiscard]] int prepares() const { return prepares_; }
    [[nodiscard]] int releases() const { return releases_; }
    [[nodiscard]] double sampleRate() const { return sampleRate_; }
    [[nodiscard]] std::size_t maxFrames() const { return maxFrames_; }
    [[nodiscard]] int blocks() const { return blocks_; }

private:
    std::size_t channels_;
    float gain_;
    int prepares_{0};
    int releases_{0};
    double sampleRate_{0.0};
    std::size_t maxFrames_{0};
    int blocks_{0};
};

} // namespace gc::test
