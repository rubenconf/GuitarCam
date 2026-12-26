# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# Hexagonal module rules: who may link whom.
#
# Every core module and adapter is created through gc_add_core_module() / gc_add_adapter(), which
# record the links that the architecture (.github/CONTRIBUTING.md) allows. gc_verify_architecture(), called at the end of the
# top-level CMakeLists.txt, fails configuration if any of those targets links anything else, even
# when the link was added later with a plain target_link_libraries().

# Core modules and their allowed core dependencies.
set(GC_CORE_MODULES gc_base gc_audio gc_plugins gc_video gc_record gc_session gc_application)
set(GC_CORE_DEPS_gc_base "")
set(GC_CORE_DEPS_gc_audio gc_base)
set(GC_CORE_DEPS_gc_plugins gc_base gc_audio)
set(GC_CORE_DEPS_gc_video gc_base)
set(GC_CORE_DEPS_gc_record gc_base)
set(GC_CORE_DEPS_gc_session gc_base)
set(GC_CORE_DEPS_gc_application gc_base gc_audio gc_plugins gc_video gc_record gc_session)

# Header-only, domain-neutral utility libraries vetted for use inside the core.
set(GC_CORE_UTILITY_LIBRARIES SPSCQueue::SPSCQueue)

# The libraries adapters wrap; the adapter's name prefix says which one.
set(GC_ADAPTER_FRAMEWORKS gc_juce gc_ffmpeg gc_net)

function(_gc_register_architecture_target target allowed_links)
    set_property(TARGET ${target} PROPERTY GC_ALLOWED_LINKS "${allowed_links}")
    set_property(GLOBAL APPEND PROPERTY GC_ARCHITECTURE_TARGETS ${target})
endfunction()

# gc_add_core_module(<name> SOURCES <files...> [DEPENDS <core modules...>])
# A core module: standard C++ only, never a framework, media library or OS library.
function(gc_add_core_module name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "SOURCES;DEPENDS")
    if(NOT name IN_LIST GC_CORE_MODULES)
        message(FATAL_ERROR "Architecture violation: ${name} is not a known core module (add it to GuitarCamModules.cmake and CONTRIBUTING.md)")
    endif()

    add_library(${name} STATIC ${ARG_SOURCES})
    target_include_directories(${name} PUBLIC "${PROJECT_SOURCE_DIR}/src")
    target_link_libraries(${name} PUBLIC ${ARG_DEPENDS})
    gc_set_project_warnings(${name})

    _gc_register_architecture_target(${name} "${GC_CORE_DEPS_${name}};${GC_CORE_UTILITY_LIBRARIES}")
endfunction()

# gc_mark_resource_library(<target>)
# Marks a data-only library (embedded files such as fonts, no code of its own) that adapters may embed.
function(gc_mark_resource_library target)
    set_property(TARGET ${target} PROPERTY GC_RESOURCE_LIBRARY TRUE)
endfunction()

# gc_add_adapter(<name> SOURCES <files...> PORTS_OF <core modules...> [USES <libraries...>]
#                [RESOURCES <resource libraries...>])
# An adapter: implements ports of the given core modules with the one library its name announces
# (gc_juce_* → gc_juce, gc_ffmpeg_* → gc_ffmpeg, gc_net_* → gc_net) or with OS libraries (only gc_os).
# Only gc_ffmpeg_cli may also use gc_os (process spawning). RESOURCES are data-only libraries
# marked with gc_mark_resource_library().
function(gc_add_adapter name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "" "SOURCES;PORTS_OF;USES;RESOURCES")
    if(NOT name MATCHES "^gc_(juce|ffmpeg|net)_[a-z_]+$" AND NOT name STREQUAL "gc_os")
        message(FATAL_ERROR "Architecture violation: adapter name ${name} must be gc_juce_<capability>, gc_ffmpeg_<capability>, gc_net_<capability> or gc_os")
    endif()

    foreach(module IN LISTS ARG_PORTS_OF)
        if(NOT module IN_LIST GC_CORE_MODULES)
            message(FATAL_ERROR "Architecture violation: ${name} implements ports of ${module}, which is not a core module")
        endif()
    endforeach()

    foreach(library IN LISTS ARG_USES)
        if(library IN_LIST GC_ADAPTER_FRAMEWORKS)
            # gc_juce_* adapters wrap gc_juce, gc_ffmpeg_* adapters wrap gc_ffmpeg, gc_net_* adapters wrap gc_net, gc_os wraps none.
            if(NOT name MATCHES "^${library}_")
                message(FATAL_ERROR "Architecture violation: ${name} may not use ${library} (the adapter's name says which library it wraps)")
            endif()
        elseif(library STREQUAL "gc_os")
            if(NOT name STREQUAL "gc_ffmpeg_cli")
                message(FATAL_ERROR "Architecture violation: only gc_ffmpeg_cli may use gc_os, not ${name}")
            endif()
        elseif(NOT name STREQUAL "gc_os")
            message(FATAL_ERROR "Architecture violation: ${name} may not use ${library} (adapters use gc_juce, gc_ffmpeg or gc_net; OS libraries belong to gc_os)")
        endif()
    endforeach()

    foreach(resource IN LISTS ARG_RESOURCES)
        set(is_resource FALSE)
        if(TARGET ${resource})
            get_target_property(is_resource ${resource} GC_RESOURCE_LIBRARY)
        endif()
        if(NOT is_resource)
            message(FATAL_ERROR "Architecture violation: ${name} embeds ${resource}, which is not a resource library")
        endif()
    endforeach()

    add_library(${name} STATIC ${ARG_SOURCES})
    target_include_directories(${name} PUBLIC "${PROJECT_SOURCE_DIR}/src")
    target_link_libraries(${name} PUBLIC gc_base ${ARG_PORTS_OF} PRIVATE ${ARG_USES} ${ARG_RESOURCES})
    gc_set_project_warnings(${name})

    _gc_register_architecture_target(${name} "gc_base;${ARG_PORTS_OF};${ARG_USES};${ARG_RESOURCES}")
endfunction()

# Fails configuration if a registered target links something its rules do not allow.
function(gc_verify_architecture)
    get_property(targets GLOBAL PROPERTY GC_ARCHITECTURE_TARGETS)
    set(violations "")
    foreach(target IN LISTS targets)
        get_target_property(links ${target} LINK_LIBRARIES)
        get_target_property(allowed ${target} GC_ALLOWED_LINKS)
        if(NOT links)
            continue()
        endif()
        foreach(link IN LISTS links)
            if(NOT link IN_LIST allowed)
                string(APPEND violations "\n  ${target} -> ${link}")
            endif()
        endforeach()
    endforeach()

    if(violations)
        message(FATAL_ERROR "Architecture violation: links not allowed by the architecture:${violations}")
    endif()
    list(LENGTH targets target_count)
    message(STATUS "Architecture check: ${target_count} module targets follow the dependency rules")
endfunction()
