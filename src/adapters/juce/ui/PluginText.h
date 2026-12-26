// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"
#include "core/base/Error.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::adapters {

/// The browser's status line: scan progress, or how many plugins are known and how many failed to scan.
[[nodiscard]] ::juce::String describeBrowserStatus(const application::PluginBrowserState& browser);

/// Heading and explanation for a plugin action that failed (load, scan, add from file).
struct PluginProblemText {
    ::juce::String heading;
    ::juce::String message;
};
[[nodiscard]] PluginProblemText describePluginProblem(const Error& error);

} // namespace gc::adapters
