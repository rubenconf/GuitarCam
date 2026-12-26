# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# gc_ffmpeg_cli: everything about the ffmpeg program: the finalize command line, its progress, and running it through gc_os.
gc_add_adapter(gc_ffmpeg_cli
    SOURCES
        FfmpegMediaFinalizer.h
        FfmpegMediaFinalizer.cpp
        FfmpegProgress.h
        FfmpegProgress.cpp
        FinalizeCommand.h
        FinalizeCommand.cpp
    PORTS_OF
        gc_record
    USES
        gc_os)
