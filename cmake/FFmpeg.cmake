# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# gc_ffmpeg: the FFmpeg libraries GuitarCam links, dynamically on every platform (LGPL).
# Only FFmpeg adapters link it. Code may only use APIs present in FFmpeg 9.0.2.
#
# Linux: the libraries of the dev shell (Nix, 9.0.2), found with pkg-config.
# Windows: our own build of FFmpeg 9.1, made by tools/build-ffmpeg-windows from FFmpeg's own code only. Pass the path of its
# <name>-lgpl-shared.zip as GC_FFMPEG_ARCHIVE; configuration fails unless it has the pinned SHA-256 (after a rebuild of your
# own, pass its SHA-256 as GC_FFMPEG_WIN64_SHA256). Its DLLs are copied next to the test executables and packaged
# (cmake/Packaging.cmake uses GC_FFMPEG_ROOT, GC_FFMPEG_WIN64_NAME and GC_FFMPEG_IMPORTED_TARGETS).

add_library(gc_ffmpeg INTERFACE)

if(WIN32)
    set(GC_FFMPEG_WIN64_NAME "ffmpeg-n9.1-34-g0cad0744d7-guitarcam")
    set(GC_FFMPEG_WIN64_SHA256 "" CACHE STRING "SHA-256 of your own build of ${GC_FFMPEG_WIN64_NAME}-lgpl-shared.zip; empty: the pinned one")
    set(ffmpeg_sha256 "232dc45b30df1765488e7735a127515de1e5472ea7fa43a43334176d64ed0932")
    if(GC_FFMPEG_WIN64_SHA256)
        set(ffmpeg_sha256 "${GC_FFMPEG_WIN64_SHA256}")
    endif()
    set(GC_FFMPEG_ARCHIVE "" CACHE FILEPATH "${GC_FFMPEG_WIN64_NAME}-lgpl-shared.zip, made by tools/build-ffmpeg-windows")

    if(NOT EXISTS "${GC_FFMPEG_ARCHIVE}")
        message(FATAL_ERROR "FFmpeg: set GC_FFMPEG_ARCHIVE to ${GC_FFMPEG_WIN64_NAME}-lgpl-shared.zip "
            "(made by tools/build-ffmpeg-windows; see README.md)")
    endif()
    file(SHA256 "${GC_FFMPEG_ARCHIVE}" actual_sha256)
    if(NOT actual_sha256 STREQUAL ffmpeg_sha256)
        message(FATAL_ERROR "FFmpeg: ${GC_FFMPEG_ARCHIVE} has SHA-256 ${actual_sha256}, but the pinned file has ${ffmpeg_sha256}")
    endif()

    # Extracted once per pinned archive; the stamp file records which one.
    set(GC_FFMPEG_ROOT "${CMAKE_BINARY_DIR}/_deps/${GC_FFMPEG_WIN64_NAME}")
    set(ffmpeg_stamp "${GC_FFMPEG_ROOT}.sha256")
    if(EXISTS "${ffmpeg_stamp}")
        file(READ "${ffmpeg_stamp}" extracted_sha256)
    endif()
    if(NOT extracted_sha256 STREQUAL ffmpeg_sha256)
        file(REMOVE_RECURSE "${GC_FFMPEG_ROOT}" "${GC_FFMPEG_ROOT}-unpacked")
        file(ARCHIVE_EXTRACT INPUT "${GC_FFMPEG_ARCHIVE}" DESTINATION "${GC_FFMPEG_ROOT}-unpacked")
        file(RENAME "${GC_FFMPEG_ROOT}-unpacked/${GC_FFMPEG_WIN64_NAME}-lgpl-shared" "${GC_FFMPEG_ROOT}")
        file(REMOVE_RECURSE "${GC_FFMPEG_ROOT}-unpacked")
        file(WRITE "${ffmpeg_stamp}" "${ffmpeg_sha256}")
    endif()

    # <library>-<major>.dll; the majors are the FFmpeg 9 ones. avfilter is a
    # runtime dependency of avdevice, so it is declared too and its DLL gets copied.
    foreach(library_and_major IN ITEMS avutil-61 avcodec-63 avformat-63 avdevice-63 avfilter-12 swscale-10 swresample-7)
        string(REPLACE "-" ";" parts "${library_and_major}")
        list(GET parts 0 library)
        add_library(ffmpeg::${library} SHARED IMPORTED)
        set_target_properties(ffmpeg::${library} PROPERTIES
            IMPORTED_LOCATION "${GC_FFMPEG_ROOT}/bin/${library_and_major}.dll"
            IMPORTED_IMPLIB "${GC_FFMPEG_ROOT}/lib/${library}.lib"
            INTERFACE_INCLUDE_DIRECTORIES "${GC_FFMPEG_ROOT}/include")
        target_link_libraries(gc_ffmpeg INTERFACE ffmpeg::${library})
        list(APPEND GC_FFMPEG_IMPORTED_TARGETS ffmpeg::${library})
    endforeach()
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavdevice libavformat libavcodec libswresample libswscale libavutil)
    target_link_libraries(gc_ffmpeg INTERFACE PkgConfig::FFMPEG)
endif()
