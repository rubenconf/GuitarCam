# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_core_module(gc_video
    SOURCES
        Camera.h
        Camera.cpp
        CameraPreview.h
        CameraPreview.cpp
        FrameBuffer.h
        FrameBuffer.cpp
        PhoneClock.h
        PhoneClock.cpp
        PhoneSession.h
        PhoneSession.cpp
        PreviewFrame.h
        VideoCapture.h
        VideoCapture.cpp
        ports/CameraCatalog.h
        ports/CameraStream.h
        ports/PhoneServer.h
        ports/PreviewDecoder.h
    DEPENDS gc_base)
