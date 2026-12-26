// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "adapters/juce/ui/SettingsView.h"
#include "core/application/AppState.h"
#include "core/application/ports/AppActions.h"
#include "core/application/ports/AppStateObserver.h"
#include "core/video/FrameBuffer.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::adapters {

class MainContent;

/// The application's top-level window. Closing it is the user's "quit" intent; it says "Loading" until the first
/// `AppState`, shows every one and draws the camera preview from `preview`. `folders` are the ones the settings open.
class MainWindow final : public ::juce::DocumentWindow, public application::AppStateObserver {
public:
    MainWindow(const ::juce::String& title, application::AppActions& actions, video::FrameBuffer& preview,
        AppFolders folders = {});

    void closeButtonPressed() override;
    void resized() override;
    void show(const application::AppState& state) override;

private:
    /// Sizes and places the window so that it fits the main display (`fitWindow`).
    void openOnScreen();

    application::AppActions& actions_;
    MainContent* content_; // owned by the window (setContentOwned)

    JUCE_LEAK_DETECTOR(MainWindow)
};

} // namespace gc::adapters
