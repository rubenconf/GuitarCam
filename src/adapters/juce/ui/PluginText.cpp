// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/PluginText.h"

namespace gc::adapters {

::juce::String describeBrowserStatus(const application::PluginBrowserState& browser)
{
    if (browser.scanning) {
        if (browser.scanTotal == 0) {
            return TRANS("Looking for plugins...");
        }
        return TRANS("Scanning plugin {done} of {total}: {file}")
            .replace("{done}", ::juce::String{static_cast<int>(browser.scanDone + 1)})
            .replace("{total}", ::juce::String{static_cast<int>(browser.scanTotal)})
            .replace("{file}", ::juce::File{::juce::String::fromUTF8(browser.scanCurrent.c_str())}.getFileName());
    }
    auto text = browser.knownCount == 0
        ? TRANS("No plugins found yet. Press Rescan to look for installed VST3 plugins.")
        : TRANS("{count} plugins installed.").replace("{count}", ::juce::String{static_cast<int>(browser.knownCount)});
    if (browser.failedCount > 0) {
        text += " " +
            TRANS("{count} could not be scanned and are skipped; use \"Add from file\" to try one again.")
                .replace("{count}", ::juce::String{static_cast<int>(browser.failedCount)});
    }
    return text;
}

PluginProblemText describePluginProblem(const Error& error)
{
    switch (error.code) {
    case ErrorCode::NotFound:
        return {.heading = TRANS("Plugin not found"),
            .message = TRANS("It is no longer installed where GuitarCam found it. Rescan, or add it from its file.")};
    case ErrorCode::Unimplemented:
        return {.heading = TRANS("This plugin cannot be used on a track"),
            .message = TRANS("GuitarCam hosts effects with a mono or stereo input and output; this plugin has none "
                             "of those layouts.")};
    case ErrorCode::Unavailable:
        return {.heading = TRANS("Could not look for plugins"),
            .message = TRANS("The plugin scanner did not start. Security software may have blocked it; the log has "
                             "the details.")};
    case ErrorCode::InvalidArgument:
        return {.heading = TRANS("No effect in this file"),
            .message = TRANS("The file holds no effect plugin GuitarCam can load. Instruments are not supported.")};
    default:
        return {.heading = TRANS("The plugin could not be loaded"),
            .message = TRANS("It refused to start: it may need to be activated or updated. The log has the details.")};
    }
}

} // namespace gc::adapters
