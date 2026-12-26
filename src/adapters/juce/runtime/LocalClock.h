// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <chrono>

namespace gc::adapters {

/// The computer's local date and time, to the second (take folders are named after it).
[[nodiscard]] std::chrono::local_seconds localNow();

} // namespace gc::adapters
