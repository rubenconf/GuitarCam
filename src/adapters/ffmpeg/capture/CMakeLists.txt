# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_adapter(gc_ffmpeg_capture
    SOURCES
        DshowFrameRate.h
        DshowFrameRate.cpp
        FfmpegCameraStream.h
        FfmpegCameraStream.cpp
        FfmpegPreviewDecoder.h
        FfmpegPreviewDecoder.cpp
        FfmpegVideoSink.h
        FfmpegVideoSink.cpp
    PORTS_OF
        gc_video
        gc_record
    USES
        gc_ffmpeg)
