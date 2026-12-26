# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_adapter(gc_juce_runtime
    SOURCES
        JuceAppLifecycle.h
        JuceAppLifecycle.cpp
        JuceAppPaths.h
        JuceAppPaths.cpp
        JuceInstanceLock.h
        JuceInstanceLock.cpp
        JuceLogFile.h
        JuceLogFile.cpp
        JuceTimer.h
        JuceTimer.cpp
        LocalClock.h
        LocalClock.cpp
        PathConversion.h
        PathConversion.cpp
    PORTS_OF
        gc_application
    USES
        gc_juce)
