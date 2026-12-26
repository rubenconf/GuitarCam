# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_adapter(gc_juce_audio_device
    SOURCES
        JuceAudioDevice.h
        JuceAudioDevice.cpp
    PORTS_OF
        gc_audio
    USES
        gc_juce)
