// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace gc::adapters {

/// The IPv4 address this PC has in the network it uses, for a phone in the same one. Nothing without a network. Asks
/// the system only: nothing is sent.
[[nodiscard]] std::optional<std::string> localAddress();

/// An address that only exists inside a home or office network (or this PC): the phone page answers nobody else.
[[nodiscard]] bool isPrivateAddress(std::string_view address);

} // namespace gc::adapters
