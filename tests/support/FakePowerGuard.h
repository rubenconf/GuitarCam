// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/ports/PowerGuard.h"

namespace gc::test {

class FakePowerGuard final : public application::PowerGuard {
public:
    void keepAwake(bool isAwake) override { awake = isAwake; }

    bool awake{false};
};

} // namespace gc::test
