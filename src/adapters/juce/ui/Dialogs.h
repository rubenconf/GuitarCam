// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <functional>

namespace gc::adapters {

/// Tells the user that GuitarCam is already open; calls `onClosed` when they dismiss it.
void showAlreadyRunning(std::function<void()> onClosed);

} // namespace gc::adapters
