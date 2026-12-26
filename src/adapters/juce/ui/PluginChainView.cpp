// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/PluginChainView.h"

#include "adapters/juce/ui/CameraText.h"
#include "adapters/juce/ui/RecordingText.h"
#include "adapters/juce/ui/Theme.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <utility>

namespace gc::adapters {

namespace {

::juce::String toJuce(const std::string& text)
{
    return ::juce::String::fromUTF8(text.c_str());
}

} // namespace

/// One plugin: name (and "missing" or "loading"), Bypass, Edit, and a menu to move or remove it.
class PluginChainView::Row final : public ::juce::Component {
public:
    Row(application::AppActions& actions, std::size_t index, const application::PluginSlotView& slot, std::size_t count,
        bool locked)
    {
        const auto name = toJuce(slot.name);
        setComponentID("slot-" + ::juce::String{static_cast<int>(index)});
        setTitle(name);
        setFocusContainerType(::juce::Component::FocusContainerType::focusContainer);

        const auto note = slot.missing ? TRANS("(missing)") : TRANS("(loading...)");
        label_.setText(slot.missing || slot.loading ? name + " " + note : name, ::juce::dontSendNotification);
        label_.setFont(::juce::Font{theme::bodyFont()});
        label_.setMinimumHorizontalScale(1.0F); // an ellipsis, never squeezed letters
        const auto nameColour = slot.bypassed ? theme::textSecondary : theme::textPrimary;
        label_.setColour(::juce::Label::textColourId, slot.missing ? theme::warning : nameColour);
        label_.setTooltip(slot.missing ? TRANS("This plugin is not installed or could not be loaded. Its settings are "
                                               "kept; install it and restart GuitarCam to hear it again.")
                                       : name + utf8(middleDot) + toJuce(slot.vendor));
        addAndMakeVisible(label_);

        bypass_.setButtonText(TRANS("Bypass"));
        bypass_.setComponentID("bypass");
        bypass_.setTitle(TRANS("Bypass") + " " + name);
        bypass_.setClickingTogglesState(true);
        bypass_.setToggleState(slot.bypassed, ::juce::dontSendNotification);
        bypass_.setEnabled(!slot.missing);
        bypass_.setTooltip(TRANS("Skip this plugin; it keeps its settings"));
        bypass_.onClick = [&actions, index, this] { actions.setPluginBypassed(index, bypass_.getToggleState()); };
        addAndMakeVisible(bypass_);

        edit_.setButtonText(slot.editorOpen ? TRANS("Close") : TRANS("Edit"));
        edit_.setComponentID("edit");
        edit_.setTitle((slot.editorOpen ? TRANS("Close the window of") : TRANS("Open the window of")) + " " + name);
        edit_.setEnabled(slot.hasEditor && !slot.missing);
        edit_.onClick = [&actions, index, open = slot.editorOpen] {
            if (open) {
                actions.closePluginEditor(index);
            } else {
                actions.openPluginEditor(index);
            }
        };
        addAndMakeVisible(edit_);

        more_.setButtonText(utf8("\xe2\x8b\xaf")); // ⋯
        more_.setComponentID("more");
        more_.setTitle(TRANS("Move or remove") + " " + name);
        more_.setTooltip(locked ? lockedTooltip() : TRANS("Move or remove this plugin"));
        more_.setEnabled(!locked);
        menu_.addItem(TRANS("Move up"), index > 0, false, [&actions, index] { actions.movePlugin(index, index - 1); });
        menu_.addItem(
            TRANS("Move down"), index + 1 < count, false, [&actions, index] { actions.movePlugin(index, index + 1); });
        menu_.addSeparator();
        menu_.addItem(TRANS("Remove"), [&actions, index] { actions.removePlugin(index); });
        more_.onClick = [this] { menu_.showMenuAsync(::juce::PopupMenu::Options{}.withTargetComponent(more_)); };
        addAndMakeVisible(more_);
    }

    [[nodiscard]] const ::juce::PopupMenu& menu() const noexcept { return menu_; }

    void resized() override
    {
        auto area = getLocalBounds();
        more_.setBounds(area.removeFromRight(theme::controlHeight));
        area.removeFromRight(theme::space2);
        edit_.setBounds(area.removeFromRight(theme::smallButtonWidth));
        area.removeFromRight(theme::space2);
        bypass_.setBounds(area.removeFromRight(theme::smallButtonWidth));
        area.removeFromRight(theme::space2);
        label_.setBounds(area);
    }

private:
    ::juce::Label label_;
    ::juce::TextButton bypass_;
    ::juce::TextButton edit_;
    ::juce::TextButton more_;
    ::juce::PopupMenu menu_;
};

PluginChainView::PluginChainView(application::AppActions& actions)
    : actions_(actions)
{
    setTitle(TRANS("Plugins"));
    setFocusContainerType(::juce::Component::FocusContainerType::focusContainer);

    empty_.setFont(::juce::Font{theme::bodyFont()});
    empty_.setColour(::juce::Label::textColourId, theme::textSecondary);
    addAndMakeVisible(empty_);
}

PluginChainView::~PluginChainView()
{
    cancelPendingUpdate();
}

void PluginChainView::show(const application::AppState& state)
{
    const bool locked = state.recording.structureLocked();
    empty_.setText(state.pluginTrack == audio::TrackId::Backing
            ? TRANS("No plugins: you hear the song as it is.")
            : TRANS("No plugins: you hear your instrument as it comes in."),
        ::juce::dontSendNotification);
    if (state.shownPlugins() == shown_ && locked == locked_) {
        return;
    }
    shown_ = state.shownPlugins();
    locked_ = locked;
    // Keep keyboard focus on the same button of the same row (or the nearest row) across the rebuild.
    std::optional<std::pair<std::size_t, ::juce::String>> focus;
    if (auto* focused = ::juce::Component::getCurrentlyFocusedComponent(); focused != nullptr) {
        const auto row = std::ranges::find_if(rows_, [focused](const auto& r) { return r->isParentOf(focused); });
        if (row != rows_.end()) {
            focus.emplace(static_cast<std::size_t>(row - rows_.begin()), focused->getComponentID());
        }
    }

    std::ranges::move(rows_, std::back_inserter(retired_));
    rows_.clear();
    for (auto& row : retired_) {
        removeChildComponent(row.get());
    }
    triggerAsyncUpdate();
    for (std::size_t i = 0; i < shown_.size(); ++i) {
        rows_.push_back(std::make_unique<Row>(actions_, i, shown_[i], shown_.size(), locked_));
        addAndMakeVisible(*rows_.back());
    }
    empty_.setVisible(shown_.empty());
    resized();
    if (onHeightChanged_) {
        onHeightChanged_();
    }
    if (focus) {
        restoreFocus(focus->first, focus->second);
    }
}

void PluginChainView::restoreFocus(std::size_t row, const ::juce::String& componentId)
{
    if (rows_.empty()) {
        if (onFocusLeft_) {
            onFocusLeft_();
        }
        return;
    }
    auto& target = *rows_[std::min(row, rows_.size() - 1)];
    auto* button = target.findChildWithID(componentId);
    if (button == nullptr || !button->isEnabled()) {
        button = target.findChildWithID("bypass");
    }
    if (button != nullptr && button->isEnabled()) {
        button->grabKeyboardFocus();
    }
}

void PluginChainView::handleAsyncUpdate()
{
    retired_.clear();
}

const ::juce::PopupMenu& PluginChainView::rowMenu(std::size_t row) const
{
    return rows_.at(row)->menu();
}

int PluginChainView::preferredHeight() const
{
    const auto rows = std::max<std::size_t>(rows_.size(), 1);
    return static_cast<int>(rows) * (theme::controlHeight + theme::space2);
}

void PluginChainView::resized()
{
    auto area = getLocalBounds();
    empty_.setBounds(area.removeFromTop(theme::controlHeight));
    area = getLocalBounds();
    for (auto& row : rows_) {
        row->setBounds(area.removeFromTop(theme::controlHeight));
        area.removeFromTop(theme::space2);
    }
}

} // namespace gc::adapters
