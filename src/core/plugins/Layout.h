// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>
#include <span>

namespace gc::plugins {

/// Channel counts of a plugin's main input and output buses.
struct Layout {
    std::size_t inputs{0};
    std::size_t outputs{0};

    bool operator==(const Layout&) const = default;
};

/// The layouts a track accepts, best first: stereo → stereo, mono → mono, mono → stereo
/// (amp simulators), stereo → mono. A host tries them in this order and refuses a plugin that takes none.
[[nodiscard]] std::span<const Layout> preferredLayouts() noexcept;

/// How many channel buffers a plugin with `layout` processes in place: the larger side.
[[nodiscard]] std::size_t processingChannels(Layout layout) noexcept;

} // namespace gc::plugins
