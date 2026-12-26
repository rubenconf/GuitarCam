// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/ports/LogSink.h"

#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace gc::test {

/// In-memory `LogSink` that honours the port contract (thread-safe, whole lines).
class FakeLogSink final : public LogSink {
public:
    void write(std::string_view line) override
    {
        const std::scoped_lock lock{mutex_};
        lines_.emplace_back(line);
    }

    [[nodiscard]] std::vector<std::string> lines() const
    {
        const std::scoped_lock lock{mutex_};
        return lines_;
    }

private:
    mutable std::mutex mutex_;
    std::vector<std::string> lines_;
};

} // namespace gc::test
