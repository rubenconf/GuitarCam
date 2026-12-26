// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/InputSource.h"

#include <filesystem>
#include <string>
#include <string_view>

namespace gc::application {

/// The stored form of an input choice: "none", "mono <channel>" or "stereo <left> <right>".
[[nodiscard]] std::string toText(const audio::InputSource& source);
/// Reads the stored form; anything else gives no input.
[[nodiscard]] audio::InputSource inputFromText(std::string_view text);

/// Documents, logs and the UI keep paths as UTF-8 text.
[[nodiscard]] std::string toText(const std::filesystem::path& path);
[[nodiscard]] std::filesystem::path pathFromText(std::string_view text);

} // namespace gc::application
