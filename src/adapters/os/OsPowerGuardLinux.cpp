// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/os/OsPowerGuard.h"

namespace gc::adapters {

OsPowerGuard::~OsPowerGuard()
{
    keepAwake(false);
}

void OsPowerGuard::keepAwake(bool awake)
{
    awake_ = awake; // no system call on Linux yet (see the class comment)
}

} // namespace gc::adapters
