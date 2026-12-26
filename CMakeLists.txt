# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

cmake_minimum_required(VERSION 3.25)

project(GuitarCam
    VERSION 1.0.0
    DESCRIPTION "Record yourself playing through VST3 plugins and get one synced video"
    LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

# Release builds must not carry the folder they were built in: __FILE__ in JUCE's assertions would.
if(MSVC)
    cmake_path(NATIVE_PATH PROJECT_SOURCE_DIR nativeSourceDir)
    add_compile_options("$<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:C,CXX>>:/d1trimfile:${nativeSourceDir}>")
endif()

include(CTest)
include(CompilerWarnings)
include(Dependencies)
include(Juce)
include(FFmpeg)
include(Notices)
include(GuitarCamModules)
include(Net)

add_subdirectory(src)
include(Packaging)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# Must stay last: checks every target declared above against the dependency rules.
gc_verify_architecture()
