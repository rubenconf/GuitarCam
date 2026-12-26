// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/Dialogs.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <utility>

namespace gc::adapters {

void showAlreadyRunning(std::function<void()> onClosed)
{
    const auto options = ::juce::MessageBoxOptions::makeOptionsOk(::juce::MessageBoxIconType::InfoIcon,
        "GuitarCam is already running", "Switch to the GuitarCam window that is already open.");
    ::juce::NativeMessageBox::showForOptionsAsync(options, [callback = std::move(onClosed)](int) { callback(); });
}

} // namespace gc::adapters
