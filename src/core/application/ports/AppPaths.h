// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <filesystem>

namespace gc::application {

/// Driven port: where GuitarCam keeps its own files.
class AppPaths {
public:
    AppPaths() = default;
    AppPaths(const AppPaths&) = delete;
    AppPaths& operator=(const AppPaths&) = delete;
    AppPaths(AppPaths&&) = delete;
    AppPaths& operator=(AppPaths&&) = delete;
    virtual ~AppPaths() = default;

    /// Per-user application data folder: settings, session, plugin list, logs. May not exist yet.
    [[nodiscard]] virtual std::filesystem::path dataDirectory() const = 0;
    /// Where takes go until the player chooses another folder. May not exist yet.
    [[nodiscard]] virtual std::filesystem::path defaultTakesDirectory() const = 0;
};

} // namespace gc::application
