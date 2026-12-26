# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_resources(gc_juce_ui_fonts
    HEADER_NAME GuitarCamFonts.h
    NAMESPACE gc_fonts
    SOURCES
        "${PROJECT_SOURCE_DIR}/resources/fonts/InterVariable.ttf")

gc_add_adapter(gc_juce_ui
    SOURCES
        AudioStatusText.h
        AudioStatusText.cpp
        BackingStrip.h
        BackingStrip.cpp
        CameraModePicker.h
        CameraModePicker.cpp
        CameraText.h
        CameraText.cpp
        Dialogs.h
        Dialogs.cpp
        GainSlider.h
        GainSlider.cpp
        InputChoices.h
        InputChoices.cpp
        LevelMeter.h
        LevelMeter.cpp
        MainWindow.h
        MainWindow.cpp
        PluginBrowser.h
        PluginBrowser.cpp
        PluginChainView.h
        PluginChainView.cpp
        PluginText.h
        PluginText.cpp
        RecordingText.h
        RecordingText.cpp
        SettingsView.h
        SettingsView.cpp
        Theme.h
        Theme.cpp
        QrCodeView.h
        QrCodeView.cpp
        RecordingPanel.h
        RecordingPanel.cpp
        TrackStrip.h
        TrackStrip.cpp
        VideoView.h
        VideoView.cpp
        WaveformView.h
        WaveformView.cpp
        WindowFit.h
        WindowFit.cpp
    PORTS_OF
        gc_application
    USES
        gc_juce
    RESOURCES
        gc_juce_ui_fonts)
