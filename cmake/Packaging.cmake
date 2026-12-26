# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# The portable Windows ZIP, made with CPack from the install rules below:
#
#   GuitarCam-<version>-windows-x64/
#     ReadMe.txt, GuitarCam.exe, the FFmpeg DLLs, the MSVC runtime DLLs (app-local), ffmpeg.exe
#     licenses/  GuitarCam licence and notice, third-party notices, FFmpeg LGPL (DLLs) and GPL (ffmpeg.exe) texts,
#                and FFmpeg-source.zip: the complete source of the DLLs and of ffmpeg.exe (LGPL/GPL corresponding source)
#
# Only the "app" component is packaged, so install rules of fetched dependencies never reach the ZIP.
# ffmpeg.exe and the source come from the same build as the DLLs (tools/build-ffmpeg-windows): pass the paths of its
# <name>-gpl.zip as GC_FFMPEG_CLI_ARCHIVE and <name>-source.zip as GC_FFMPEG_SOURCE_ARCHIVE to enable packaging
# (configuration fails unless they have the pinned SHA-256). Without them, nothing is packaged, so builds that only
# compile and test do not need them.
# Build the ZIP: cmake --build --preset windows-release && cpack --preset windows-release

if(NOT WIN32)
    return()
endif()

# Pinned SHA-256 values; after a build of your own, pass its values as GC_FFMPEG_CLI_SHA256 and GC_FFMPEG_SOURCE_SHA256.
set(GC_FFMPEG_CLI_SHA256 "" CACHE STRING "SHA-256 of your own build of ${GC_FFMPEG_WIN64_NAME}-gpl.zip; empty: the pinned one")
set(GC_FFMPEG_SOURCE_SHA256 "" CACHE STRING "SHA-256 of your own build of ${GC_FFMPEG_WIN64_NAME}-source.zip; empty: the pinned one")
set(ffmpeg_CLI_sha256 "0bcd86009ceb4de015a4af08c5041c25ee0d253bfbc438c86d4be9e791aba21c")
set(ffmpeg_SOURCE_sha256 "f80b94425fa62d11654c97751ce6b86901e6d9391cb21561389430f773c5b49c")
foreach(archive IN ITEMS CLI SOURCE)
    if(GC_FFMPEG_${archive}_SHA256)
        set(ffmpeg_${archive}_sha256 "${GC_FFMPEG_${archive}_SHA256}")
    endif()
endforeach()
set(ffmpeg_cli_name "${GC_FFMPEG_WIN64_NAME}-gpl")
set(GC_FFMPEG_CLI_ARCHIVE "" CACHE FILEPATH "${ffmpeg_cli_name}.zip, made by tools/build-ffmpeg-windows")
set(GC_FFMPEG_SOURCE_ARCHIVE "" CACHE FILEPATH "${GC_FFMPEG_WIN64_NAME}-source.zip, made by tools/build-ffmpeg-windows")

if(NOT GC_FFMPEG_CLI_ARCHIVE OR NOT GC_FFMPEG_SOURCE_ARCHIVE)
    message(STATUS "Packaging: off (set GC_FFMPEG_CLI_ARCHIVE and GC_FFMPEG_SOURCE_ARCHIVE to build the ZIP)")
    return()
endif()
foreach(archive IN ITEMS CLI SOURCE)
    if(NOT EXISTS "${GC_FFMPEG_${archive}_ARCHIVE}")
        message(FATAL_ERROR "Packaging: GC_FFMPEG_${archive}_ARCHIVE does not exist: ${GC_FFMPEG_${archive}_ARCHIVE}")
    endif()
    file(SHA256 "${GC_FFMPEG_${archive}_ARCHIVE}" actual_sha256)
    if(NOT actual_sha256 STREQUAL ffmpeg_${archive}_sha256)
        message(FATAL_ERROR "Packaging: ${GC_FFMPEG_${archive}_ARCHIVE} has SHA-256 ${actual_sha256}, but the pinned file has "
            "${ffmpeg_${archive}_sha256}")
    endif()
endforeach()

# Extracted once per pinned archive.
set(ffmpeg_cli_root "${CMAKE_BINARY_DIR}/_deps/${ffmpeg_cli_name}")
set(ffmpeg_cli_stamp "${ffmpeg_cli_root}.sha256")
if(EXISTS "${ffmpeg_cli_stamp}")
    file(READ "${ffmpeg_cli_stamp}" extracted_sha256)
endif()
if(NOT extracted_sha256 STREQUAL ffmpeg_CLI_sha256)
    file(REMOVE_RECURSE "${ffmpeg_cli_root}")
    file(ARCHIVE_EXTRACT INPUT "${GC_FFMPEG_CLI_ARCHIVE}" DESTINATION "${CMAKE_BINARY_DIR}/_deps")
    file(WRITE "${ffmpeg_cli_stamp}" "${ffmpeg_CLI_sha256}")
endif()

install(TARGETS GuitarCam RUNTIME DESTINATION . COMPONENT app)
install(IMPORTED_RUNTIME_ARTIFACTS ${GC_FFMPEG_IMPORTED_TARGETS} RUNTIME DESTINATION . COMPONENT app)
install(PROGRAMS "${ffmpeg_cli_root}/bin/ffmpeg.exe" DESTINATION . COMPONENT app)

set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
set(CMAKE_INSTALL_SYSTEM_RUNTIME_COMPONENT app)
include(InstallRequiredSystemLibraries)

install(FILES "${PROJECT_SOURCE_DIR}/resources/guide/ReadMe.txt" DESTINATION . COMPONENT app)
install(FILES "${PROJECT_SOURCE_DIR}/LICENSE" DESTINATION licenses RENAME GuitarCam-LICENSE.txt COMPONENT app)
install(FILES "${PROJECT_SOURCE_DIR}/NOTICE" DESTINATION licenses RENAME GuitarCam-NOTICE.txt COMPONENT app)
install(FILES "${GC_THIRD_PARTY_NOTICES}" DESTINATION licenses COMPONENT app)
install(FILES "${GC_FFMPEG_ROOT}/LICENSE.txt" DESTINATION licenses RENAME FFmpeg-libraries-LICENSE.txt COMPONENT app)
install(FILES "${ffmpeg_cli_root}/LICENSE.txt" DESTINATION licenses RENAME ffmpeg-exe-LICENSE.txt COMPONENT app)
install(FILES "${GC_FFMPEG_SOURCE_ARCHIVE}" DESTINATION licenses RENAME FFmpeg-source.zip COMPONENT app)
install(DIRECTORY "${ffmpeg_cli_root}/runtime-licenses/" DESTINATION licenses/MinGW-w64-runtime COMPONENT app)

set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME GuitarCam)
set(CPACK_PACKAGE_FILE_NAME "GuitarCam-${PROJECT_VERSION}-windows-x64")
set(CPACK_INSTALL_CMAKE_PROJECTS "${CMAKE_BINARY_DIR};${PROJECT_NAME};app;/")
include(CPack)

include("${CMAKE_CURRENT_LIST_DIR}/Installer.cmake")
