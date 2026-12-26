// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/ports/Processor.h"
#include "core/plugins/PluginDescription.h"

#include <cstddef>
#include <span>
#include <vector>

namespace gc::plugins {

/// Driven port: one loaded plugin. The audio side is `audio::Processor`, whose `channels()` the host fixed
/// when it chose the plugin's layout; everything declared here runs on the main thread.
class PluginInstance : public audio::Processor {
public:
    [[nodiscard]] virtual const PluginDescription& description() const noexcept = 0;
    /// Delay the plugin adds, in samples at the prepared rate (it may change after `prepare` or a preset change).
    [[nodiscard]] virtual std::size_t latencyFrames() const = 0;
    /// The plugin's own state blob (presets, settings), opaque to GuitarCam.
    [[nodiscard]] virtual std::vector<std::byte> state() = 0;
    virtual void restoreState(std::span<const std::byte> state) = 0;
    /// May build an editor and wait until the plugin has started up: ask once, not on every refresh.
    [[nodiscard]] virtual bool hasEditor() const = 0;
};

} // namespace gc::plugins
