// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <chrono>
#include <functional>

namespace gc::application {

/// Driven port: calls a function on the main thread at a steady interval (UI polling).
class Timer {
public:
    Timer() = default;
    Timer(const Timer&) = delete;
    Timer& operator=(const Timer&) = delete;
    Timer(Timer&&) = delete;
    Timer& operator=(Timer&&) = delete;
    virtual ~Timer() = default;

    /// Calls `tick` every `interval` until `stop`; a new `start` replaces the previous one.
    virtual void start(std::chrono::milliseconds interval, std::function<void()> tick) = 0;
    virtual void stop() = 0;
};

} // namespace gc::application
