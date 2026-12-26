// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/runtime/JuceTimer.h"

#include <utility>

namespace gc::adapters {

JuceTimer::~JuceTimer()
{
    stopTimer();
}

void JuceTimer::start(std::chrono::milliseconds interval, std::function<void()> tick)
{
    tick_ = std::move(tick);
    startTimer(static_cast<int>(interval.count()));
}

void JuceTimer::stop()
{
    stopTimer();
    tick_ = nullptr;
}

void JuceTimer::timerCallback()
{
    if (tick_) {
        tick_();
    }
}

} // namespace gc::adapters
