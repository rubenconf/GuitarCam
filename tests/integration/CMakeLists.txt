# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# Adapter tests against the real library (JUCE), so they also link gc_juce for its headers.
gc_add_tests(gc_juce_runtime
    SOURCES
        juce_runtime/InstanceLockTests.cpp
        juce_runtime/LogFileTests.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_juce_runtime gc_juce gc_test_support
    OWN_MAIN)

gc_add_tests(gc_juce_audio_device
    SOURCES
        juce_audio_device/SettingsDialogTests.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_juce_audio_device gc_juce_ui gc_juce gc_test_support)

gc_add_tests(gc_juce_audio_files
    SOURCES
        juce_audio_files/JuceAudioFileWritersTests.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_juce_audio_files gc_juce gc_test_support)

gc_add_tests(gc_juce_store
    SOURCES
        juce_store/JuceDocumentStoreTests.cpp
        juce_store/JuceTakeMetadataStoreTests.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_juce_store gc_record gc_juce gc_test_support)

gc_add_tests(gc_juce_ui
    SOURCES
        juce_ui/AudioStatusTextTests.cpp
        juce_ui/CameraUiTests.cpp
        juce_ui/ControlsTests.cpp
        juce_ui/PluginUiTests.cpp
        juce_ui/BackingUiTests.cpp
        juce_ui/RecordingUiTests.cpp
        juce_ui/ScreenshotTests.cpp
        juce_ui/ThemeTests.cpp
        juce_ui/WindowFitTests.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_juce_ui gc_juce gc_test_support)

# Learning tests for the FFmpeg build we link (versions, codecs, devices).
gc_add_tests(gc_ffmpeg
    SOURCES ffmpeg/FfmpegLibraryTests.cpp
    LINKS gc_ffmpeg)

# The scanner worker the plugin host tests start: the production worker with a fake plugin format.
# A JUCE application: on Windows its entry point is WinMain, so it is a GUI-subsystem executable like the app.
add_executable(gc_test_plugin_scan_worker WIN32 juce_plugin_host/TestScanWorkerMain.cpp)
target_link_libraries(gc_test_plugin_scan_worker PRIVATE gc_juce_plugin_host gc_juce gc_test_support)
gc_set_project_warnings(gc_test_plugin_scan_worker)

gc_add_tests(gc_juce_plugin_host
    SOURCES
        juce_plugin_host/JucePluginHostTests.cpp
        juce_plugin_host/PluginWindowsTests.cpp
        juce_plugin_host/RealPluginTests.cpp
        ../support/AllocationGuard.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_juce_plugin_host gc_juce gc_test_support)
target_compile_definitions(gc_juce_plugin_host_tests
    PRIVATE
        GC_TEST_SCAN_WORKER="$<TARGET_FILE:gc_test_plugin_scan_worker>"
        GC_APP_EXECUTABLE="$<TARGET_FILE:GuitarCam>")
add_dependencies(gc_juce_plugin_host_tests gc_test_plugin_scan_worker GuitarCam)

gc_add_tests(gc_ffmpeg_capture
    SOURCES
        ffmpeg_capture/DshowFrameRateTests.cpp
        ffmpeg_capture/FfmpegCameraStreamTests.cpp
        ffmpeg_capture/FfmpegPreviewDecoderTests.cpp
        ffmpeg_capture/FfmpegVideoSinkTests.cpp
    LINKS gc_ffmpeg_capture gc_video gc_record gc_ffmpeg gc_test_support)

# The songs are made by the real ffmpeg (on PATH, see gc_ffmpeg_cli below).
gc_add_tests(gc_ffmpeg_audio
    SOURCES
        ffmpeg_audio/FfmpegBackingLoaderTests.cpp
    LINKS gc_ffmpeg_audio gc_audio gc_os gc_test_support)

# A small program the child process tests run, so they behave the same on every OS.
add_executable(gc_test_child_helper ../support/ChildHelper.cpp)
gc_set_project_warnings(gc_test_child_helper)

gc_add_tests(gc_os
    SOURCES
        os/ChildProcessTests.cpp
    LINKS gc_os gc_test_support)
target_compile_definitions(gc_os_tests PRIVATE GC_CHILD_HELPER_PATH="$<TARGET_FILE:gc_test_child_helper>")
add_dependencies(gc_os_tests gc_test_child_helper)

# The finalize command, its progress, and a whole synthetic take through the real ffmpeg (on PATH; on Windows CI the pinned
# ffmpeg.exe).
gc_add_tests(gc_ffmpeg_cli
    SOURCES
        ffmpeg_cli/FfmpegProgressTests.cpp
        ffmpeg_cli/FinalizeCommandTests.cpp
        ffmpeg_cli/FinalizeSyncTests.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_ffmpeg_cli gc_ffmpeg_capture gc_juce_audio_files gc_audio gc_record gc_os gc_ffmpeg gc_juce gc_test_support)

# The phone's server, over this PC's own address only (127.0.0.1): nothing here makes the firewall ask.
gc_add_tests(gc_net_phone
    SOURCES
        net_phone/CertificateTests.cpp
        net_phone/PhoneHttpServerTests.cpp
    LINKS gc_net_phone gc_video gc_net gc_test_support)

# Whole takes with a real browser as the phone. Hidden: they need Chrome or Edge and last as long as their takes.
gc_add_tests(gc_phone_end_to_end
    SOURCES
        phone_end_to_end/Browser.h
        phone_end_to_end/Browser.cpp
        phone_end_to_end/PhoneTakeEndToEndTests.cpp
        ../support/JuceAssertionsFail.cpp
    LINKS gc_net_phone gc_ffmpeg_capture gc_ffmpeg_cli gc_juce_audio_files gc_juce_store gc_os gc_application gc_net
        gc_ffmpeg gc_juce gc_test_support)
