# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_core_module(gc_session
    SOURCES
        Document.h
        Document.cpp
        LoadPolicy.h
        LoadPolicy.cpp
        Session.h
        Session.cpp
        Settings.h
        Settings.cpp
        ports/DocumentStore.h
    DEPENDS gc_base)
