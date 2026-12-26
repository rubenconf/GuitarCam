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

/// The track's plugin chain: one row per plugin (name, Bypass, Edit, and a menu to move or remove it).
/// Rows are rebuilt when the chain changes; the old rows are deleted later, because the click that changed the chain
/// may still be running inside one of their buttons.
class PluginChainView final : public ::juce::Component, private ::juce::AsyncUpdater {
public:
    explicit PluginChainView(application::AppActions& actions);
    ~PluginChainView() override;
    PluginChainView(const PluginChainView&) = delete;
    PluginChainView& operator=(const PluginChainView&) = delete;
    PluginChainView(PluginChainView&&) = delete;
    PluginChainView& operator=(PluginChainView&&) = delete;

    void show(const application::AppState& state);
    void resized() override;
    /// `callback` runs after the rows changed, so the owner can lay out again.
    void setOnHeightChanged(std::function<void()> callback) { onHeightChanged_ = std::move(callback); }
    /// `callback` runs when the last plugin was removed while one of its buttons had keyboard focus.
    void setOnFocusLeft(std::function<void()> callback) { onFocusLeft_ = std::move(callback); }

    /// Height that shows every row.
    [[nodiscard]] int preferredHeight() const;
    /// What the row's menu offers, for tests.
    [[nodiscard]] const ::juce::PopupMenu& rowMenu(std::size_t row) const;

private:
    class Row;

    void handleAsyncUpdate() override;
    void restoreFocus(std::size_t row, const ::juce::String& componentId);

    application::AppActions& actions_;
    std::vector<std::unique_ptr<Row>> retired_;
    std::function<void()> onHeightChanged_;
    std::function<void()> onFocusLeft_;
    std::vector<std::unique_ptr<Row>> rows_;
    std::vector<application::PluginSlotView> shown_;
    bool locked_{false}; ///< a take records: the rows cannot move or go
    ::juce::Label empty_;
};

} // namespace gc::adapters
