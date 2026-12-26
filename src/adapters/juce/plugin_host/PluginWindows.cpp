// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/plugin_host/PluginWindows.h"

#include <utility>

namespace gc::adapters {

class PluginWindows::Window final : public ::juce::DocumentWindow {
public:
    Window(::juce::AudioProcessorEditor* editor, const ::juce::String& title, std::function<void()> onCloseButton)
        : DocumentWindow(title, ::juce::Colours::black,
              ::juce::DocumentWindow::closeButton | ::juce::DocumentWindow::minimiseButton)
        , onCloseButton_(std::move(onCloseButton))
    {
        setUsingNativeTitleBar(true);
        setContentOwned(editor, true);
        setResizable(editor->isResizable(), false);
    }

    void closeButtonPressed() override
    {
        // The owner destroys this window: do it after this call returns.
        ::juce::MessageManager::callAsync([callback = onCloseButton_] { callback(); });
    }

private:
    std::function<void()> onCloseButton_;
};

PluginWindows::PluginWindows() = default;

PluginWindows::~PluginWindows()
{
    closeAll();
}

void PluginWindows::open(::juce::AudioPluginInstance& plugin, const ::juce::String& title,
    const std::string& positionKey, std::function<void()> onClosedByUser)
{
    if (const auto found = windows_.find(&plugin); found != windows_.end()) {
        found->second->toFront(true);
        return;
    }
    auto* const editor = plugin.createEditorAndMakeActive();
    if (editor == nullptr) {
        return;
    }
    // The callback may run after the plugin is gone: it looks the plugin up again by address.
    auto window = std::make_unique<Window>(editor, title,
        [this, alive = std::weak_ptr<bool>{alive_}, key = &plugin, onClosedByUser = std::move(onClosedByUser)] {
            if (alive.lock() != nullptr && windows_.contains(key)) {
                forget(*key);
                onClosedByUser();
            }
        });
    const auto position = positions_.find(positionKey);
    if (position != positions_.end()) {
        window->setTopLeftPosition(position->second);
    } else {
        window->centreWithSize(window->getWidth(), window->getHeight());
    }
    window->setName(title);
    window->getProperties().set("positionKey", ::juce::String{positionKey});
    window->setVisible(true);
    windows_.emplace(&plugin, std::move(window));
}

void PluginWindows::close(const ::juce::AudioPluginInstance& plugin)
{
    if (windows_.contains(&plugin)) {
        forget(plugin);
    }
}

void PluginWindows::closeAll()
{
    while (!windows_.empty()) {
        forget(*windows_.begin()->first);
    }
}

bool PluginWindows::isOpen(const ::juce::AudioPluginInstance& plugin) const
{
    return windows_.contains(&plugin);
}

void PluginWindows::forget(const ::juce::AudioPluginInstance& plugin)
{
    const auto found = windows_.find(&plugin);
    auto& window = *found->second;
    positions_[window.getProperties()["positionKey"].toString().toStdString()] = window.getPosition();
    // JUCE's contract: the plugin hears that its editor goes before the editor is deleted.
    if (auto* editor = dynamic_cast<::juce::AudioProcessorEditor*>(window.getContentComponent()); editor != nullptr) {
        editor->processor.editorBeingDeleted(editor);
    }
    windows_.erase(found); // deletes the editor (content owned) before the plugin can go
}

} // namespace gc::adapters
