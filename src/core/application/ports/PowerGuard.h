// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace gc::application {

/// Driven port: keeps the computer and its screen awake while a take records (no sleep, no screen saver).
/// Main thread only.
class PowerGuard {
public:
    PowerGuard() = default;
    PowerGuard(const PowerGuard&) = delete;
    PowerGuard& operator=(const PowerGuard&) = delete;
    PowerGuard(PowerGuard&&) = delete;
    PowerGuard& operator=(PowerGuard&&) = delete;
    virtual ~PowerGuard() = default;

    /// True from the start of a take to its end; false lets the system sleep again. Repeated calls are harmless.
    virtual void keepAwake(bool awake) = 0;
};

} // namespace gc::application
