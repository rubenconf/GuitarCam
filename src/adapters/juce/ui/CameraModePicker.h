// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"
#include "core/application/ports/AppActions.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <string>
#include <vector>

namespace gc::adapters {

/// Choosing the camera and its mode: the connected cameras, and the chosen camera's modes grouped by
/// size ("1280 × 720 · 30 fps · MJPEG"), nothing preselected. Keyboard: Tab between the camera box and the list,
/// Enter or double click uses the selected mode, Escape cancels.
class CameraModePicker final : public ::juce::Component, private ::juce::ListBoxModel {
public:
    explicit CameraModePicker(application::AppActions& actions);
    ~CameraModePicker() override;
    CameraModePicker(const CameraModePicker&) = delete;
    CameraModePicker& operator=(const CameraModePicker&) = delete;
    CameraModePicker(CameraModePicker&&) = delete;
    CameraModePicker& operator=(CameraModePicker&&) = delete;

    void show(const application::CameraState& camera);

    void paint(::juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const ::juce::KeyPress& key) override;

    /// The rows as screen readers hear them, for tests.
    [[nodiscard]] ::juce::StringArray rowNames();

private:
    int getNumRows() override;
    void paintListBoxItem(int row, ::juce::Graphics& g, int width, int height, bool selected) override;
    void returnKeyPressed(int row) override;
    void listBoxItemDoubleClicked(int row, const ::juce::MouseEvent& event) override;
    ::juce::String getNameForRow(int row) override;
    void selectedRowsChanged(int lastRowSelected) override;

    void useSelected();
    /// True when `row` starts a new size group (its size is drawn; later rows of the group leave it blank).
    [[nodiscard]] bool startsGroup(std::size_t row) const;

    application::AppActions& actions_;
    std::vector<application::CameraChoice> devices_;
    std::string deviceId_;
    std::vector<video::CameraMode> modes_;
    ::juce::Label cameraLabel_;
    ::juce::ComboBox camera_;
    ::juce::Label modesLabel_;
    ::juce::ListBox list_;
    ::juce::Label hint_;
    ::juce::TextButton refresh_;
    ::juce::TextButton cancel_;
    ::juce::TextButton use_;
};

} // namespace gc::adapters
