// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/PluginBrowser.h"

#include "adapters/juce/ui/PluginText.h"
#include "adapters/juce/ui/Theme.h"

#include <utility>

namespace gc::adapters {

namespace {

constexpr int rowHeight = 36;

::juce::String toJuce(const std::string& text)
{
    return ::juce::String::fromUTF8(text.c_str());
}

} // namespace

PluginBrowser::PluginBrowser(application::AppActions& actions)
    : actions_(actions)
{
    setTitle(TRANS("Add a plugin"));
    setFocusContainerType(::juce::Component::FocusContainerType::keyboardFocusContainer);

    searchLabel_.setText(TRANS("Search"), ::juce::dontSendNotification);
    searchLabel_.setFont(::juce::Font{theme::bodyFont()});
    searchLabel_.setColour(::juce::Label::textColourId, theme::textSecondary);
    searchLabel_.attachToComponent(&search_, false);
    search_.setComponentID("search");
    search_.setTitle(TRANS("Search plugins by name or maker"));
    search_.setFont(::juce::Font{theme::bodyFont()});
    search_.setJustification(::juce::Justification::centredLeft);
    search_.setIndents(theme::space2, 0);
    search_.setTextToShowWhenEmpty(TRANS("Name or maker"), theme::textSecondary);
    search_.onTextChange = [this] { actions_.setPluginSearch(search_.getText().toStdString()); };
    search_.onReturnKey = [this] { addSelected(); };
    addAndMakeVisible(search_);

    list_.setComponentID("list");
    list_.setModel(this);
    list_.setTitle(TRANS("Installed plugins"));
    list_.setRowHeight(rowHeight);
    list_.setColour(::juce::ListBox::backgroundColourId, theme::surfaceRaised);
    addAndMakeVisible(list_);

    add_.setComponentID("add");
    add_.setButtonText(TRANS("Add"));
    add_.setTooltip(TRANS("Add the selected plugin at the end of the chain (Enter)"));
    add_.setEnabled(false);
    add_.onClick = [this] { addSelected(); };
    addAndMakeVisible(add_);

    rescan_.setComponentID("rescan");
    rescan_.setButtonText(TRANS("Rescan"));
    rescan_.setTooltip(TRANS("Look for installed VST3 plugins again (plugins that failed before are skipped)"));
    rescan_.onClick = [this] { actions_.scanPlugins(); };
    addAndMakeVisible(rescan_);

    fromFile_.setComponentID("fromFile");
    fromFile_.setButtonText(TRANS("Add from file..."));
    fromFile_.setTooltip(TRANS("Choose a .vst3 plugin file and add it"));
    fromFile_.onClick = [this] { chooseFile(); };
    addAndMakeVisible(fromFile_);

    status_.setFont(::juce::Font{theme::bodyFont()});
    status_.setColour(::juce::Label::textColourId, theme::textSecondary);
    status_.setJustificationType(::juce::Justification::topLeft);
    status_.setMinimumHorizontalScale(1.0F); // wrap, never squeeze the letters
    addAndMakeVisible(status_);

    setSize(560, 520);
}

PluginBrowser::~PluginBrowser()
{
    list_.setModel(nullptr);
}

void PluginBrowser::show(const application::AppState& state)
{
    const auto& browser = state.pluginBrowser;
    if (browser.results != results_) {
        results_ = browser.results;
        list_.updateContent();
        list_.repaint();
        if (!results_.empty() && list_.getSelectedRow() < 0) {
            list_.selectRow(0);
        }
    }
    add_.setEnabled(list_.getSelectedRow() >= 0 && !results_.empty());
    rescan_.setButtonText(browser.scanning ? TRANS("Stop scan") : TRANS("Rescan"));
    rescan_.onClick = browser.scanning ? std::function<void()>{[this] { actions_.cancelPluginScan(); }}
                                       : std::function<void()>{[this] { actions_.scanPlugins(); }};
    fromFile_.setEnabled(!browser.scanning);
    const auto text = describeBrowserStatus(browser);
    if (text != status_.getText()) {
        status_.setText(text, ::juce::dontSendNotification);
    }
}

void PluginBrowser::paint(::juce::Graphics& g)
{
    g.fillAll(theme::surface);
}

void PluginBrowser::resized()
{
    auto area = getLocalBounds().reduced(theme::space4);
    area.removeFromTop(theme::space6); // the attached "Search" label
    search_.setBounds(area.removeFromTop(theme::controlHeight));
    area.removeFromTop(theme::space2);
    auto buttons = area.removeFromBottom(theme::controlHeight);
    area.removeFromBottom(theme::space2);
    status_.setBounds(area.removeFromBottom(2 * rowHeight));
    area.removeFromBottom(theme::space2);
    list_.setBounds(area);
    add_.setBounds(buttons.removeFromRight(theme::buttonWidth));
    fromFile_.setBounds(buttons.removeFromLeft(theme::buttonWidth));
    buttons.removeFromLeft(theme::space2);
    rescan_.setBounds(buttons.removeFromLeft(theme::buttonWidth));
}

int PluginBrowser::getNumRows()
{
    return static_cast<int>(results_.size());
}

void PluginBrowser::paintListBoxItem(int row, ::juce::Graphics& g, int width, int height, bool selected)
{
    if (row < 0 || static_cast<std::size_t>(row) >= results_.size()) {
        return;
    }
    const auto& plugin = results_[static_cast<std::size_t>(row)];
    if (selected) {
        g.fillAll(theme::accent.withAlpha(0.35F));
    }
    auto area = ::juce::Rectangle<int>{width, height}.reduced(theme::space2, 0);
    g.setFont(::juce::Font{theme::bodyFont()});
    g.setColour(theme::textPrimary);
    g.drawText(toJuce(plugin.name), area.removeFromLeft(width * 3 / 5), ::juce::Justification::centredLeft, true);
    g.setColour(theme::textSecondary);
    g.drawText(toJuce(plugin.vendor), area, ::juce::Justification::centredRight, true);
}

void PluginBrowser::returnKeyPressed(int /*row*/)
{
    addSelected();
}

void PluginBrowser::listBoxItemDoubleClicked(int /*row*/, const ::juce::MouseEvent& /*event*/)
{
    addSelected();
}

::juce::String PluginBrowser::getNameForRow(int row)
{
    if (row < 0 || static_cast<std::size_t>(row) >= results_.size()) {
        return {};
    }
    const auto& plugin = results_[static_cast<std::size_t>(row)];
    return toJuce(plugin.name) + ", " + toJuce(plugin.vendor);
}

void PluginBrowser::selectedRowsChanged(int lastRowSelected)
{
    add_.setEnabled(lastRowSelected >= 0);
}

void PluginBrowser::addSelected()
{
    const int row = list_.getSelectedRow();
    if (row >= 0 && static_cast<std::size_t>(row) < results_.size()) {
        actions_.addPlugin(results_[static_cast<std::size_t>(row)].id);
        if (onAdded_) {
            onAdded_();
        }
    }
}

void PluginBrowser::chooseFile()
{
    chooser_ = std::make_unique<::juce::FileChooser>(TRANS("Choose a VST3 plugin"), ::juce::File{}, "*.vst3");
    chooser_->launchAsync(::juce::FileBrowserComponent::openMode | ::juce::FileBrowserComponent::canSelectFiles |
            ::juce::FileBrowserComponent::canSelectDirectories,
        [this](const ::juce::FileChooser& chooser) {
            const auto file = chooser.getResult();
            if (file != ::juce::File{}) {
                actions_.addPluginFromFile(file.getFullPathName().toStdString());
                if (onAdded_) {
                    onAdded_();
                }
            }
        });
}

} // namespace gc::adapters
