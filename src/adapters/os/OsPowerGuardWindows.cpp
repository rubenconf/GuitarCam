// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/os/OsPowerGuard.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace gc::adapters {

OsPowerGuard::~OsPowerGuard()
{
    keepAwake(false);
}

void OsPowerGuard::keepAwake(bool awake)
{
    if (awake == awake_) {
        return;
    }
    // ES_CONTINUOUS keeps the request until it is replaced; it belongs to the calling (main) thread.
    ::SetThreadExecutionState(awake ? ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED : ES_CONTINUOUS);
    awake_ = awake;
}

} // namespace gc::adapters
