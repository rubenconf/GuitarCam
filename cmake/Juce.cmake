# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# gc_juce: every JUCE module GuitarCam uses, compiled once.
#
# JUCE modules are INTERFACE libraries that add their sources to every consumer, so they may only be
# linked PRIVATE and into a single target. This follows JUCE's own "shared code" static library
# (JUCEUtils.cmake, juce_add_plugin / _juce_link_plugin_wrapper): modules are linked PRIVATE and the
# include directories and compile definitions are re-exported to consumers. Only JUCE adapters and
# the app link gc_juce; which JUCE headers each adapter may include is checked by
# tools/check-includes.

add_library(gc_juce STATIC)

target_link_libraries(gc_juce
    PRIVATE
        juce::juce_core
        juce::juce_events
        juce::juce_data_structures
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_gui_basics
        juce::juce_gui_extra)

target_compile_definitions(gc_juce
    PRIVATE
        JUCE_STANDALONE_APPLICATION=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_PLUGINHOST_VST3=1
        JUCE_USE_MP3AUDIOFORMAT=1
        # Assertions go through juce::Logger, so tests can turn them into failures (tests/support).
        JUCE_LOG_ASSERTIONS=1
        $<$<PLATFORM_ID:Windows>:JUCE_ASIO=1>
        $<$<PLATFORM_ID:Linux>:JUCE_JACK=1>)

# Consumers must compile JUCE headers exactly as gc_juce was compiled.
target_compile_definitions(gc_juce
    INTERFACE $<TARGET_GENEX_EVAL:gc_juce,$<TARGET_PROPERTY:gc_juce,COMPILE_DEFINITIONS>>)

# SYSTEM: our strict warnings (-Werror) apply to our code, not to JUCE headers.
target_include_directories(gc_juce
    SYSTEM INTERFACE $<TARGET_PROPERTY:gc_juce,INCLUDE_DIRECTORIES>)

# gc_add_resources(<name> HEADER_NAME <header> NAMESPACE <namespace> SOURCES <files...>)
# Embeds files (fonts, images) in a data-only library with JUCE's binary-data generator; JUCE
# adapters list it under RESOURCES in gc_add_adapter().
function(gc_add_resources name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "HEADER_NAME;NAMESPACE" "SOURCES")
    juce_add_binary_data(${name} HEADER_NAME ${ARG_HEADER_NAME} NAMESPACE ${ARG_NAMESPACE} SOURCES ${ARG_SOURCES})
    gc_mark_resource_library(${name})
endfunction()
