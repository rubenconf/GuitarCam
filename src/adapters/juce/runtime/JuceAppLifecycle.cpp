// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/runtime/JuceAppLifecycle.h"

#include <juce_events/juce_events.h>

namespace gc::adapters {

void JuceAppLifecycle::quit()
{
    ::juce::JUCEApplicationBase::quit();
}

} // namespace gc::adapters
