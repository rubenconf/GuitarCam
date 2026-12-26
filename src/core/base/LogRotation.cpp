// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/base/LogRotation.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <string_view>

namespace gc {

namespace {

constexpr std::string_view prefix = "GuitarCam_";
constexpr std::string_view suffix = ".log";

bool isLogFileName(std::string_view name) noexcept
{
    return name.size() > prefix.size() + suffix.size() && name.starts_with(prefix) && name.ends_with(suffix);
}

} // namespace

std::string logFileName(std::chrono::system_clock::time_point start)
{
    return std::format("{}{:%Y%m%dT%H%M%SZ}{}", prefix, std::chrono::floor<std::chrono::seconds>(start), suffix);
}

std::vector<std::string> staleLogFiles(std::span<const std::string> existingNames, std::size_t sessionsToKeep)
{
    std::vector<std::string> logs;
    std::ranges::copy_if(existingNames, std::back_inserter(logs), isLogFileName);
    std::ranges::sort(logs);

    const std::size_t keepExisting = sessionsToKeep > 0 ? sessionsToKeep - 1 : 0;
    if (logs.size() <= keepExisting) {
        return {};
    }
    logs.resize(logs.size() - keepExisting);
    return logs;
}

} // namespace gc
