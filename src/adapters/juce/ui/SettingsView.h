// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"
#include "core/application/ports/AppActions.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <filesystem>
#include <memory>

namespace gc::adapters {

/// Folders the settings can open.
struct AppFolders {
    std::filesystem::path logs;
    std::filesystem::path licences;
};

/// What is rarely changed: the folder of the takes, the manual sync corrections (one for the chosen camera,
/// one for the instrument, in milliseconds), where the logs are, and who made the app and with what.
class SettingsView final : public ::juce::Component {
public:
    /// `version` is the app's name and version, as the player would quote it.
    SettingsView(application::AppActions& actions, const ::juce::String& version, AppFolders folders);

    void show(const application::AppState& state);
    void paint(::juce::Graphics& g) override;
    void resized() override;

private:
    void chooseFolder();

    application::AppActions& actions_;
    AppFolders folders_;
    std::filesystem::path takesFolder_;
    ::juce::Label takesHeading_;
    ::juce::Label folder_;
    ::juce::TextButton change_;
    ::juce::TextButton useDefault_;
    ::juce::Label syncHeading_;
    ::juce::Label help_;
    ::juce::Label cameraLabel_;
    ::juce::Slider camera_;
    ::juce::Label instrumentLabel_;
    ::juce::Slider instrument_;
    ::juce::Label logsHeading_;
    ::juce::Label logsHelp_;
    ::juce::TextButton openLogs_;
    ::juce::Label aboutHeading_;
    ::juce::Label about_;
    ::juce::TextButton openLicences_;
    std::unique_ptr<::juce::FileChooser> chooser_;
};

} // namespace gc::adapters
