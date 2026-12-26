# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# The Windows installer (resources/installer/GuitarCam.nsi), from the same "app" install rules as the ZIP:
#   cmake --build --preset <windows-release> --target gc_installer  →  GuitarCam-<version>-windows-x64-setup.exe
# Needs NSIS 3 (zlib/libpng licence): makensis.exe in the PATH, or its path in GC_MAKENSIS. Without it there is no target.
# Included by Packaging.cmake, so it exists only when the ZIP can be built too.

find_program(GC_MAKENSIS makensis DOC "makensis.exe of NSIS 3, to build the installer")
if(NOT GC_MAKENSIS)
    message(STATUS "Installer: off (set GC_MAKENSIS to makensis.exe of NSIS 3)")
    return()
endif()

cmake_path(GET GC_MAKENSIS PARENT_PATH nsis_root)
set(GC_INSTALLER "${CMAKE_BINARY_DIR}/GuitarCam-${PROJECT_VERSION}-windows-x64-setup.exe")
add_custom_target(gc_installer
    COMMAND "${CMAKE_COMMAND}"
        "-DBINARY_DIR=${CMAKE_BINARY_DIR}"
        "-DCONFIG=$<CONFIG>"
        "-DMAKENSIS=${GC_MAKENSIS}"
        "-DNSIS_LICENSE=${nsis_root}/COPYING"
        "-DSCRIPT=${PROJECT_SOURCE_DIR}/resources/installer/GuitarCam.nsi"
        "-DVERSION=${PROJECT_VERSION}"
        "-DICON=$<TARGET_PROPERTY:GuitarCam,BINARY_DIR>/GuitarCam_artefacts/JuceLibraryCode/icon.ico"
        "-DOUTFILE=${GC_INSTALLER}"
        -P "${CMAKE_CURRENT_LIST_DIR}/BuildInstaller.cmake"
    DEPENDS GuitarCam
    COMMENT "Building ${GC_INSTALLER}"
    VERBATIM)
