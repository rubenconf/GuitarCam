// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace gc::adapters {

/// Gives Mbed TLS its mutexes and starts its random numbers; everything that uses it calls this first. Any thread, any
/// number of times: only the first call does something. False when Mbed TLS refuses to start.
[[nodiscard]] bool startMbedTls();

} // namespace gc::adapters
