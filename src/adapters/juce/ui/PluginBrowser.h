// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"
#include "core/application/ports/AppActions.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <utility>
#include <vector>

namespace gc::adapters {

/// Choosing a plugin to add: search box, list of installed effects, Rescan, "Add from file…", scan progress
/// and failures. Keyboard: type to search, Down moves into the list, Enter adds the selected plugin.
class PluginBrowser final : public ::juce::Component, private ::juce::ListBoxModel {
public:
    explicit PluginBrowser(application::AppActions& actions);
    ~PluginBrowser() override;
    PluginBrowser(const PluginBrowser&) = delete;
    PluginBrowser& operator=(const PluginBrowser&) = delete;
    PluginBrowser(PluginBrowser&&) = delete;
    PluginBrowser& operator=(PluginBrowser&&) = delete;

    void show(const application::AppState& state);
    /// `callback` runs after the player chose a plugin to add.
    void setOnAdded(std::function<void()> callback) { onAdded_ = std::move(callback); }

    void paint(::juce::Graphics& g) override;
    void resized() override;

    /// The status line under the list (scan progress, counts, failures), for tests and screen readers.
    [[nodiscard]] ::juce::String statusText() const { return status_.getText(); }

private:
    int getNumRows() override;
    void paintListBoxItem(int row, ::juce::Graphics& g, int width, int height, bool selected) override;
    void returnKeyPressed(int row) override;
    void listBoxItemDoubleClicked(int row, const ::juce::MouseEvent& event) override;
    ::juce::String getNameForRow(int row) override;
    void selectedRowsChanged(int lastRowSelected) override;

    void addSelected();
    void chooseFile();

    application::AppActions& actions_;
    std::vector<application::PluginChoice> results_;
    ::juce::Label searchLabel_;
    ::juce::TextEditor search_;
    ::juce::ListBox list_;
    ::juce::TextButton add_;
    ::juce::TextButton rescan_;
    ::juce::TextButton fromFile_;
    ::juce::Label status_;
    std::unique_ptr<::juce::FileChooser> chooser_;
    std::function<void()> onAdded_;
};

} // namespace gc::adapters
