# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

gc_add_tests(gc_base
    SOURCES
        base/Base64Tests.cpp
        base/ErrorTests.cpp
        base/LogRotationTests.cpp
        base/LogTests.cpp
    LINKS gc_base gc_test_support)

gc_add_tests(gc_application
    SOURCES
        application/AppControllerTests.cpp
        application/AudioDeviceControllerTests.cpp
        application/BackingControllerTests.cpp
        application/CameraControllerTests.cpp
        application/CatalogDocumentTests.cpp
        application/LiveAudioTests.cpp
        application/MeterBallisticsTests.cpp
        application/PhoneTakeTests.cpp
        application/PluginChainTests.cpp
        application/RecordingControllerTests.cpp
        application/SessionMappingTests.cpp
    LINKS gc_application gc_test_support)

# AllocationGuard.cpp replaces the global allocation functions for this executable only.
gc_add_tests(gc_audio
    SOURCES
        audio/AudioEngineTests.cpp
        audio/ChainTests.cpp
        audio/GainTests.cpp
        audio/InputSourceTests.cpp
        audio/PeakMeterTests.cpp
        audio/SnapshotPublisherTests.cpp
        audio/TransportTests.cpp
        ../support/AllocationGuard.cpp
    LINKS gc_audio gc_test_support)

gc_add_tests(gc_session
    SOURCES
        session/DocumentTests.cpp
        session/SessionTests.cpp
        session/SettingsTests.cpp
    LINKS gc_session gc_test_support)

gc_add_tests(gc_plugins
    SOURCES
        plugins/LayoutTests.cpp
        plugins/PluginCatalogTests.cpp
    LINKS gc_plugins gc_test_support)

gc_add_tests(gc_video
    SOURCES
        video/CameraPreviewTests.cpp
        video/CameraTests.cpp
        video/PhoneClockTests.cpp
        video/PhoneSessionTests.cpp
        video/VideoCaptureTests.cpp
    LINKS gc_video gc_test_support)

gc_add_tests(gc_record
    SOURCES
        record/ClockTrackTests.cpp
        record/FinalizeJobTests.cpp
        record/FinalizePlanTests.cpp
        record/StemWriterTests.cpp
        record/SyncModelTests.cpp
        record/TakeFolderTests.cpp
        record/TakeRecoveryTests.cpp
        record/VideoRecorderTests.cpp
    LINKS gc_record gc_test_support)
