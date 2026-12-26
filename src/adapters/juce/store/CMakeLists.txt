# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_adapter(gc_juce_store
    SOURCES
        JuceDocumentStore.h
        JuceDocumentStore.cpp
        JuceTakeMetadataStore.h
        JuceTakeMetadataStore.cpp
    PORTS_OF
        gc_session
        gc_record
    USES
        gc_juce)
