// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <juce_events/juce_events.h>

#include <chrono>
#include <functional>

namespace gc::test {

/// Runs the JUCE message loop on the calling (message) thread until `done()` is true or `timeout` passes; returns
/// `done()`. JUCE allows one dispatch loop per MessageManager: call it once per test case (each test case owns its
/// `ScopedJuceInitialiser_GUI`).
inline bool runMessageLoopUntil(const std::function<bool()>& done, std::chrono::milliseconds timeout)
{
    class Watch final : public juce::Timer {
    public:
        Watch(const std::function<bool()>& done, std::chrono::milliseconds timeout)
            : done_{done}
            , deadline_{std::chrono::steady_clock::now() + timeout}
        {
            startTimer(10);
        }
        Watch(const Watch&) = delete;
        Watch& operator=(const Watch&) = delete;
        Watch(Watch&&) = delete;
        Watch& operator=(Watch&&) = delete;
        ~Watch() override { stopTimer(); }

    private:
        void timerCallback() override
        {
            if (done_() || std::chrono::steady_clock::now() >= deadline_) {
                stopTimer();
                juce::MessageManager::getInstance()->stopDispatchLoop();
            }
        }

        const std::function<bool()>& done_;
        std::chrono::steady_clock::time_point deadline_;
    };

    const Watch watch{done, timeout};
    juce::MessageManager::getInstance()->runDispatchLoop();
    return done();
}

} // namespace gc::test
