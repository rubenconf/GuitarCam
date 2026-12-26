// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/ports/LogSink.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string_view>

namespace gc::adapters {

/// `LogSink` writing one file per session with `juce::FileLogger` (thread-safe; opens the file per line).
/// On construction it deletes the oldest session files so that, with the new one, at most `sessionsToKeep`
/// remain in `directory` (rotation policy: `gc::staleLogFiles`).
class JuceLogFile final : public LogSink {
public:
    JuceLogFile(const std::filesystem::path& directory, std::string_view welcome, std::size_t sessionsToKeep);
    ~JuceLogFile() override;

    void write(std::string_view line) override;

    /// The file this session writes to.
    [[nodiscard]] std::filesystem::path file() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gc::adapters
