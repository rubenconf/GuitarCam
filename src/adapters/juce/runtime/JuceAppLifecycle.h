// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/ports/AppLifecycle.h"

namespace gc::adapters {

/// `AppLifecycle` on the running `juce::JUCEApplicationBase`.
class JuceAppLifecycle final : public application::AppLifecycle {
public:
    void quit() override;
};

} // namespace gc::adapters
