# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# The composition root: the only target that sees every adapter.
juce_add_gui_app(GuitarCam
    PRODUCT_NAME "GuitarCam"
    COMPANY_NAME "GuitarCam"
    COMPANY_COPYRIGHT "Copyright (C) 2026 Ruben. GNU AGPLv3."
    ICON_BIG "${PROJECT_SOURCE_DIR}/resources/icon/GuitarCam.svg"
    NEEDS_WEB_BROWSER FALSE
    NEEDS_CURL FALSE)

target_sources(GuitarCam PRIVATE Main.cpp)

target_compile_definitions(GuitarCam
    PRIVATE
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:GuitarCam,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:GuitarCam,JUCE_VERSION>")

target_link_libraries(GuitarCam
    PRIVATE
        gc_base
        gc_application
        gc_audio
        gc_session
        gc_video
        gc_ffmpeg_audio
        gc_ffmpeg_capture
        gc_ffmpeg_cli
        gc_os
        gc_net_phone
        gc_juce_audio_device
        gc_juce_audio_files
        gc_juce_plugin_host
        gc_plugins
        gc_record
        gc_juce_runtime
        gc_juce_store
        gc_juce_ui
        gc_juce)

gc_set_project_warnings(GuitarCam)
