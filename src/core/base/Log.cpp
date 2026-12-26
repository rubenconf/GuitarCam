// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/base/Log.h"

#include <chrono>
#include <utility>

namespace gc {

std::string_view toString(LogLevel level) noexcept
{
    switch (level) {
    case LogLevel::Error: return "ERROR";
    case LogLevel::Warn: return "WARN";
    case LogLevel::Info: return "INFO";
    }
    std::unreachable();
}

Log::Log(LogSink& sink) noexcept
    : sink_(sink)
{}

void Log::write(LogLevel level, std::string_view message)
{
    const auto now = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    sink_.write(std::format("{:%FT%TZ} {:<5} {}", now, toString(level), message));
}

} // namespace gc
