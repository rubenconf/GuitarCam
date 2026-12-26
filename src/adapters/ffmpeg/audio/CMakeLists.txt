# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_adapter(gc_ffmpeg_audio
    SOURCES
        FfmpegBackingLoader.h
        FfmpegBackingLoader.cpp
    PORTS_OF
        gc_audio
    USES
        gc_ffmpeg)
