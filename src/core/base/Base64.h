// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace gc {

/// Standard base64 (RFC 4648 §4, with '=' padding) for binary data kept in text documents, such as plugin states in
/// session.xml. Own code: the standard library has none and the core links no framework.
[[nodiscard]] std::string toBase64(std::span<const std::byte> data);

/// InvalidArgument when `text` is not padded base64 of the standard alphabet (whitespace is not accepted).
[[nodiscard]] Expected<std::vector<std::byte>> fromBase64(std::string_view text);

} // namespace gc
