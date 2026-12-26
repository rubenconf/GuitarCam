# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_core_module(gc_audio
    SOURCES
        AudioEngine.h
        AudioEngine.cpp
        BackingAudio.h
        Chain.h
        Chain.cpp
        Decibels.h
        Decibels.cpp
        InputSource.h
        InputSource.cpp
        PeakMeter.h
        PeakMeter.cpp
        SmoothedGain.h
        SmoothedGain.cpp
        SnapshotPublisher.h
        Transport.h
        Transport.cpp
        ports/AudioCallback.h
        ports/AudioDevice.h
        ports/AudioDeviceListener.h
        ports/BackingLoader.h
        ports/Processor.h
    DEPENDS gc_base)
