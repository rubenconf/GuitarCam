# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_adapter(gc_juce_plugin_host
    SOURCES
        JucePluginHost.h
        JucePluginHost.cpp
        JucePluginInstance.h
        JucePluginInstance.cpp
        PluginScanClient.h
        PluginScanClient.cpp
        PluginScanProtocol.h
        PluginScanProtocol.cpp
        PluginScanWorker.h
        PluginScanWorker.cpp
        PluginWindows.h
        PluginWindows.cpp
    PORTS_OF
        gc_plugins
    USES
        gc_juce)
