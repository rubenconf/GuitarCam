// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/PhoneSession.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace gc::adapters {

/// The frames of a batch as the page sends them, one after the other: the capture time (8 bytes), the size of the data
/// (4 bytes), 1 for a key frame (1 byte), 3 bytes unused, and the data. Numbers are little-endian. Nothing when it is
/// not exactly that.
[[nodiscard]] std::optional<std::vector<video::PhoneFrame>> parseFrames(std::string_view body);

/// An order as the page reads it (JSON).
[[nodiscard]] std::string toJson(const video::PhoneOrder& order);

} // namespace gc::adapters
