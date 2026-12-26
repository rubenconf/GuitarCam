// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/plugins/Layout.h"

#include <algorithm>
#include <array>

namespace gc::plugins {

namespace {

constexpr std::array<Layout, 4> preferred{
    Layout{.inputs = 2, .outputs = 2},
    Layout{.inputs = 1, .outputs = 1},
    Layout{.inputs = 1, .outputs = 2},
    Layout{.inputs = 2, .outputs = 1},
};

} // namespace

std::span<const Layout> preferredLayouts() noexcept
{
    return preferred;
}

std::size_t processingChannels(Layout layout) noexcept
{
    return std::max(layout.inputs, layout.outputs);
}

} // namespace gc::plugins
