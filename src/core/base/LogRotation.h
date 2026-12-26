// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <chrono>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

namespace gc {

/// Name of the log file for a session that starts at `start`: `GuitarCam_<UTC yyyymmddThhmmssZ>.log`.
/// Names sort in chronological order.
[[nodiscard]] std::string logFileName(std::chrono::system_clock::time_point start);

/// The log files (by name) to delete before a new session starts, so that with the new session's file
/// at most `sessionsToKeep` remain. Only names produced by `logFileName` are considered; the oldest go first.
[[nodiscard]] std::vector<std::string> staleLogFiles(
    std::span<const std::string> existingNames, std::size_t sessionsToKeep);

} // namespace gc
