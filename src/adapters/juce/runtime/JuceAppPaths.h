// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/ports/AppPaths.h"

namespace gc::adapters {

/// `AppPaths` on JUCE's per-user application data folder: `%APPDATA%\GuitarCam` on Windows,
/// `~/.config/GuitarCam` on Linux (JUCE takes XDG_CONFIG_HOME from `~/.config/user-dirs.dirs`, not from the
/// environment).
/// Takes go to `GuitarCam` in the user's videos folder.
class JuceAppPaths final : public application::AppPaths {
public:
    [[nodiscard]] std::filesystem::path dataDirectory() const override;
    [[nodiscard]] std::filesystem::path defaultTakesDirectory() const override;
};

} // namespace gc::adapters
