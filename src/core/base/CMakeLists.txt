# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_core_module(gc_base
    SOURCES
        Error.h
        Error.cpp
        Log.h
        Log.cpp
        LogRotation.h
        LogRotation.cpp
        Base64.h
        Base64.cpp
        RecordingTap.h
        VideoTap.h
        ports/LogSink.h)
target_link_libraries(gc_base PUBLIC SPSCQueue::SPSCQueue)
