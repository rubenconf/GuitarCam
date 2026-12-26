// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Renders the audio settings dialog to a PNG for the UI review. Hidden: it needs a display and an audio
// device. Run:  gc_juce_audio_device_tests "[screenshot]"  → build/<preset>/screenshots/audio-settings.png

#include "adapters/juce/audio_device/JuceAudioDevice.h"
#include "adapters/juce/ui/Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <catch2/catch_test_macros.hpp>

namespace {

class SilentCallback final : public gc::audio::AudioCallback {
public:
    void prepare(const gc::audio::DeviceFormat& /*format*/) override {}
    void process(const gc::audio::AudioIo& /*io*/) noexcept override {}
    void release() override {}
};

} // namespace

TEST_CASE("Audio settings dialog screenshot", "[.screenshot]")
{
    const juce::ScopedJuceInitialiser_GUI gui;
    gc::adapters::theme::LookAndFeel lookAndFeel; // as the app installs it
    juce::Desktop::getInstance().setDefaultLookAndFeel(&lookAndFeel);
    SilentCallback callback;
    gc::adapters::JuceAudioDevice device;
    REQUIRE(device.open("", callback).has_value());

    device.showSettings();

    juce::DialogWindow* dialog = nullptr;
    for (int i = 0; i < juce::Desktop::getInstance().getNumComponents(); ++i) {
        if (auto* window = dynamic_cast<juce::DialogWindow*>(juce::Desktop::getInstance().getComponent(i))) {
            dialog = window;
        }
    }
    REQUIRE(dialog != nullptr);
    CHECK(dialog->getName() == "Audio settings");
    const auto folder = juce::File::getSpecialLocation(juce::File::currentExecutableFile)
                            .getParentDirectory()
                            .getParentDirectory()
                            .getParentDirectory()
                            .getChildFile("screenshots");
    REQUIRE(folder.createDirectory().wasOk());
    const auto file = folder.getChildFile("audio-settings.png");
    file.deleteFile();
    juce::FileOutputStream out{file};
    REQUIRE(out.openedOk());
    juce::PNGImageFormat png;
    CHECK(png.writeImageToStream(dialog->createComponentSnapshot(dialog->getLocalBounds()), out));
    device.close();
    juce::Desktop::getInstance().setDefaultLookAndFeel(nullptr);
}
