// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/ports/LogSink.h"

#include <cstdint>
#include <format>
#include <string_view>
#include <utility>

namespace gc {

enum class LogLevel : std::uint8_t {
    Error, ///< An operation failed; the user may have noticed.
    Warn,  ///< Something unexpected that GuitarCam worked around.
    Info,  ///< Milestones: start, devices opened, recording started.
};

[[nodiscard]] std::string_view toString(LogLevel level) noexcept;

/// The application log: formats `<UTC time> <LEVEL> <message>` lines and writes them to a `LogSink`.
/// Thread-safe when the sink is (the `LogSink` contract requires it).
/// Never call it from the audio thread: formatting allocates (realtime-audio rules).
class Log {
public:
    explicit Log(LogSink& sink) noexcept;

    void write(LogLevel level, std::string_view message);

    template <typename... Args>
    void error(std::format_string<Args...> format, Args&&... args)
    {
        writeFormatted(LogLevel::Error, format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void warn(std::format_string<Args...> format, Args&&... args)
    {
        writeFormatted(LogLevel::Warn, format, std::forward<Args>(args)...);
    }

    template <typename... Args>
    void info(std::format_string<Args...> format, Args&&... args)
    {
        writeFormatted(LogLevel::Info, format, std::forward<Args>(args)...);
    }

private:
    template <typename... Args>
    void writeFormatted(LogLevel level, std::format_string<Args...> format, Args&&... args)
    {
        write(level, std::format(format, std::forward<Args>(args)...));
    }

    LogSink& sink_;
};

} // namespace gc
