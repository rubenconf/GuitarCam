// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/ports/PowerGuard.h"

namespace gc::adapters {

/// `PowerGuard` over the operating system: `SetThreadExecutionState` on Windows (system and display required while
/// awake). On Linux it does nothing yet (a desktop inhibit is not written yet); the dev machine is not used for takes.
class OsPowerGuard final : public application::PowerGuard {
public:
    OsPowerGuard() = default;
    OsPowerGuard(const OsPowerGuard&) = delete;
    OsPowerGuard& operator=(const OsPowerGuard&) = delete;
    OsPowerGuard(OsPowerGuard&&) = delete;
    OsPowerGuard& operator=(OsPowerGuard&&) = delete;
    ~OsPowerGuard() override;

    void keepAwake(bool awake) override;

private:
    bool awake_{false};
};

} // namespace gc::adapters
