# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_core_module(gc_record
    SOURCES
        ClockTrack.h
        ClockTrack.cpp
        FinalizeJob.h
        FinalizeJob.cpp
        FinalizePlan.h
        FinalizePlan.cpp
        StemWriter.h
        SyncModel.h
        SyncModel.cpp
        TakeFolder.h
        TakeFolder.cpp
        TakeMetadata.h
        TakeRecovery.h
        TakeRecovery.cpp
        StemWriter.cpp
        VideoRecorder.h
        VideoRecorder.cpp
        ports/AudioFileWriter.h
        ports/MediaFinalizer.h
        ports/TakeMetadataStore.h
        ports/VideoSink.h
    DEPENDS gc_base)
