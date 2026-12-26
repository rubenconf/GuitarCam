// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/ports/Timer.h"

#include <juce_events/juce_events.h>

#include <chrono>
#include <functional>

namespace gc::adapters {

/// `Timer` on JUCE's message-thread timer.
class JuceTimer final : public application::Timer, private ::juce::Timer {
public:
    JuceTimer() = default;
    JuceTimer(const JuceTimer&) = delete;
    JuceTimer& operator=(const JuceTimer&) = delete;
    JuceTimer(JuceTimer&&) = delete;
    JuceTimer& operator=(JuceTimer&&) = delete;
    ~JuceTimer() override;

    void start(std::chrono::milliseconds interval, std::function<void()> tick) override;
    void stop() override;

private:
    void timerCallback() override;

    std::function<void()> tick_;
};

} // namespace gc::adapters
