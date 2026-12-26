// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <string_view>

namespace gc {

/// Driven port: where log lines end up.
/// `write` may be called concurrently from any thread except the audio thread, which never logs.
/// Each line is stored whole and in call order per thread; lines never interleave.
class LogSink {
public:
    LogSink() = default;
    LogSink(const LogSink&) = delete;
    LogSink& operator=(const LogSink&) = delete;
    LogSink(LogSink&&) = delete;
    LogSink& operator=(LogSink&&) = delete;
    virtual ~LogSink() = default;

    /// Stores one complete line, without a line terminator.
    virtual void write(std::string_view line) = 0;
};

} // namespace gc
