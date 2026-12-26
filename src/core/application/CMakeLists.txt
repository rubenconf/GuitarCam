# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_core_module(gc_application
    SOURCES
        AppController.h
        AppController.cpp
        AppState.h
        AudioDeviceController.h
        AudioDeviceController.cpp
        BackingController.h
        BackingController.cpp
        CameraController.h
        CameraSwitch.h
        CameraController.cpp
        CatalogDocument.h
        CatalogDocument.cpp
        MeterBallistics.h
        MeterBallistics.cpp
        PluginChain.h
        PluginChain.cpp
        RecordingController.h
        RecordingController.cpp
        SessionMapping.h
        SessionMapping.cpp
        StoredDocument.h
        ports/AppPaths.h
        ports/AppActions.h
        ports/AppLifecycle.h
        ports/AppStateObserver.h
        ports/InstanceLock.h
        ports/PowerGuard.h
        ports/Timer.h
    DEPENDS gc_base gc_audio gc_plugins gc_record gc_session gc_video)
