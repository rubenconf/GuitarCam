# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_core_module(gc_plugins
    SOURCES
        Layout.h
        Layout.cpp
        PluginCatalog.h
        PluginCatalog.cpp
        PluginDescription.h
        ports/PluginHost.h
        ports/PluginInstance.h
    DEPENDS gc_base gc_audio)
