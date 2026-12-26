// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/ports/Timer.h"

#include <chrono>
#include <functional>
#include <utility>

namespace gc::test {

/// `Timer` driven by the test: `fire(n)` calls the tick n times.
class FakeTimer final : public application::Timer {
public:
    void start(std::chrono::milliseconds interval, std::function<void()> tick) override
    {
        interval_ = interval;
        tick_ = std::move(tick);
    }

    void stop() override { tick_ = nullptr; }

    void fire(int times = 1)
    {
        for (int i = 0; i < times && tick_; ++i) {
            tick_();
        }
    }

    [[nodiscard]] bool running() const { return static_cast<bool>(tick_); }
    [[nodiscard]] std::chrono::milliseconds interval() const { return interval_; }

private:
    std::function<void()> tick_;
    std::chrono::milliseconds interval_{0};
};

} // namespace gc::test
