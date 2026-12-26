// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/CameraModePicker.h"

#include "adapters/juce/ui/CameraText.h"
#include "adapters/juce/ui/Theme.h"

#include <algorithm>

namespace gc::adapters {

namespace {

constexpr int rowHeight = 36;
constexpr int sizeColumnWidth = 140;

::juce::String toJuce(const std::string& text)
{
    return ::juce::String::fromUTF8(text.c_str());
}

::juce::String sizeOf(const video::CameraMode& mode)
{
    return ::juce::String{static_cast<int>(mode.width)} + utf8(timesSign) +
        ::juce::String{static_cast<int>(mode.height)};
}

void styleLabel(::juce::Label& label, const ::juce::FontOptions& font, ::juce::Colour colour)
{
    label.setFont(::juce::Font{font});
    label.setColour(::juce::Label::textColourId, colour);
    label.setJustificationType(::juce::Justification::centredLeft);
}

} // namespace

CameraModePicker::CameraModePicker(application::AppActions& actions)
    : actions_(actions)
{
    setTitle(TRANS("Choose camera and mode"));
    setFocusContainerType(::juce::Component::FocusContainerType::keyboardFocusContainer);
    setWantsKeyboardFocus(true);

    cameraLabel_.setText(TRANS("Camera"), ::juce::dontSendNotification);
    styleLabel(cameraLabel_, theme::bodyFont(), theme::textSecondary);
    addAndMakeVisible(cameraLabel_);
    camera_.setComponentID("camera");
    camera_.setTitle(TRANS("Camera"));
    camera_.setTextWhenNoChoicesAvailable(TRANS("No camera found"));
    camera_.onChange = [this] {
        const int index = camera_.getSelectedItemIndex();
        if (index >= 0 && static_cast<std::size_t>(index) < devices_.size()) {
            actions_.selectCamera(devices_[static_cast<std::size_t>(index)].id);
        }
    };
    addAndMakeVisible(camera_);

    refresh_.setComponentID("refresh");
    refresh_.setButtonText(TRANS("Refresh"));
    refresh_.setTooltip(TRANS("Look for connected cameras again"));
    refresh_.onClick = [this] { actions_.openCameraPicker(); };
    addAndMakeVisible(refresh_);

    modesLabel_.setText(TRANS("How it films"), ::juce::dontSendNotification);
    styleLabel(modesLabel_, theme::bodyFont(), theme::textSecondary);
    addAndMakeVisible(modesLabel_);
    list_.setComponentID("modes");
    list_.setModel(this);
    list_.setTitle(TRANS("Modes: size, frame rate and format"));
    list_.setRowHeight(rowHeight);
    list_.setColour(::juce::ListBox::backgroundColourId, theme::surfaceRaised);
    addAndMakeVisible(list_);

    styleLabel(hint_, theme::bodyFont(), theme::textSecondary);
    hint_.setJustificationType(::juce::Justification::topLeft);
    addAndMakeVisible(hint_);

    cancel_.setComponentID("cancel");
    cancel_.setButtonText(TRANS("Cancel"));
    cancel_.setTooltip(TRANS("Close without changing the camera (Escape)"));
    cancel_.onClick = [this] { actions_.cancelCameraPicker(); };
    addAndMakeVisible(cancel_);

    use_.setComponentID("use");
    use_.setButtonText(TRANS("Use this mode"));
    use_.setTooltip(TRANS("Start the camera in the selected mode (Enter)"));
    use_.setEnabled(false);
    use_.onClick = [this] { useSelected(); };
    addAndMakeVisible(use_);

    setSize(560, 560);
}

CameraModePicker::~CameraModePicker()
{
    list_.setModel(nullptr);
}

void CameraModePicker::show(const application::CameraState& camera)
{
    const auto& picker = camera.picker;
    const bool devicesChanged = !std::ranges::equal(
        camera.devices, devices_, [](const auto& a, const auto& b) { return a.id == b.id && a.name == b.name; });
    if (devicesChanged) {
        devices_ = camera.devices;
        camera_.clear(::juce::dontSendNotification);
        int itemId = 1;
        for (const auto& device : devices_) {
            camera_.addItem(toJuce(device.name), itemId++);
        }
    }
    hint_.setText(picker.deviceId == application::phoneCameraId
            ? TRANS("Your phone films and GuitarCam records it. Nothing to install: you scan a code and a page opens. "
                    "Both must be in the same Wi-Fi.")
            : TRANS("MJPEG keeps the computer free for your plugins. In a dim room many webcams film fewer frames per "
                    "second than their mode says."),
        ::juce::dontSendNotification);
    const auto selected = std::ranges::find(devices_, picker.deviceId, &application::CameraChoice::id);
    camera_.setSelectedItemIndex(
        selected == devices_.end() ? -1 : static_cast<int>(selected - devices_.begin()), ::juce::dontSendNotification);
    if (picker.deviceId != deviceId_ || picker.modes != modes_) {
        deviceId_ = picker.deviceId;
        modes_ = picker.modes;
        list_.deselectAllRows(); // no preselection
        list_.updateContent();
        list_.repaint();
        use_.setEnabled(false);
        if (modes_.size() == 1) { // nothing to choose
            list_.selectRow(0);
        }
    }
}

void CameraModePicker::paint(::juce::Graphics& g)
{
    g.fillAll(theme::surface);
}

void CameraModePicker::resized()
{
    auto area = getLocalBounds().reduced(theme::space4);
    cameraLabel_.setBounds(area.removeFromTop(theme::space6));
    auto cameraRow = area.removeFromTop(theme::controlHeight);
    refresh_.setBounds(cameraRow.removeFromRight(theme::buttonWidth));
    cameraRow.removeFromRight(theme::space2);
    camera_.setBounds(cameraRow);
    area.removeFromTop(theme::space4);
    modesLabel_.setBounds(area.removeFromTop(theme::space6));
    auto buttons = area.removeFromBottom(theme::controlHeight);
    area.removeFromBottom(theme::space2);
    hint_.setBounds(area.removeFromBottom(rowHeight * 2));
    area.removeFromBottom(theme::space2);
    list_.setBounds(area);
    use_.setBounds(buttons.removeFromRight(theme::buttonWidth));
    buttons.removeFromRight(theme::space2);
    cancel_.setBounds(buttons.removeFromRight(theme::buttonWidth));
}

bool CameraModePicker::keyPressed(const ::juce::KeyPress& key)
{
    if (key == ::juce::KeyPress::escapeKey) {
        actions_.cancelCameraPicker();
        return true;
    }
    return false;
}

::juce::StringArray CameraModePicker::rowNames()
{
    ::juce::StringArray names;
    for (int row = 0; row < getNumRows(); ++row) {
        names.add(getNameForRow(row));
    }
    return names;
}

int CameraModePicker::getNumRows()
{
    return static_cast<int>(modes_.size());
}

bool CameraModePicker::startsGroup(std::size_t row) const
{
    return row == 0 || modes_[row].width != modes_[row - 1].width || modes_[row].height != modes_[row - 1].height;
}

void CameraModePicker::paintListBoxItem(int row, ::juce::Graphics& g, int width, int height, bool selected)
{
    if (row < 0 || static_cast<std::size_t>(row) >= modes_.size()) {
        return;
    }
    const auto index = static_cast<std::size_t>(row);
    const auto& mode = modes_[index];
    if (selected) {
        g.fillAll(theme::accent.withAlpha(0.35F));
    }
    if (startsGroup(index) && row > 0) {
        g.setColour(theme::textSecondary.withAlpha(0.4F));
        g.fillRect(0, 0, width, 1);
    }
    auto area = ::juce::Rectangle<int>{width, height}.reduced(theme::space2, 0);
    if (deviceId_ == application::phoneCameraId) {
        g.setFont(::juce::Font{theme::labelFont()});
        g.setColour(theme::textPrimary);
        g.drawText(getNameForRow(row), area, ::juce::Justification::centredLeft, true);
        return;
    }
    const auto sizeColumn = area.removeFromLeft(sizeColumnWidth);
    if (startsGroup(index)) {
        g.setFont(::juce::Font{theme::labelFont()});
        g.setColour(theme::textPrimary);
        g.drawText(sizeOf(mode), sizeColumn, ::juce::Justification::centredLeft, true);
    }
    g.setFont(::juce::Font{theme::bodyFont()});
    g.setColour(theme::textPrimary);
    const auto rest = describeMode(mode).fromFirstOccurrenceOf(utf8(middleDot), false, false);
    g.drawText(rest, area, ::juce::Justification::centredLeft, true);
}

void CameraModePicker::returnKeyPressed(int /*row*/)
{
    useSelected();
}

void CameraModePicker::listBoxItemDoubleClicked(int /*row*/, const ::juce::MouseEvent& /*event*/)
{
    useSelected();
}

::juce::String CameraModePicker::getNameForRow(int row)
{
    if (row < 0 || static_cast<std::size_t>(row) >= modes_.size()) {
        return {};
    }
    if (deviceId_ == application::phoneCameraId) {
        return TRANS("All your phone gives: smooth first, at its largest picture");
    }
    return describeMode(modes_[static_cast<std::size_t>(row)]);
}

void CameraModePicker::selectedRowsChanged(int lastRowSelected)
{
    use_.setEnabled(lastRowSelected >= 0);
}

void CameraModePicker::useSelected()
{
    const int row = list_.getSelectedRow();
    if (row >= 0 && static_cast<std::size_t>(row) < modes_.size()) {
        actions_.chooseCameraMode(modes_[static_cast<std::size_t>(row)]);
    }
}

} // namespace gc::adapters
