# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# Script of the gc_installer target (Installer.cmake): installs the "app" component into a clean folder, lists its files for
# the uninstaller, and runs makensis on it.

foreach(variable BINARY_DIR CONFIG MAKENSIS NSIS_LICENSE SCRIPT VERSION ICON OUTFILE)
    if(NOT DEFINED ${variable})
        message(FATAL_ERROR "BuildInstaller: ${variable} is not set")
    endif()
endforeach()
foreach(file MAKENSIS NSIS_LICENSE SCRIPT ICON)
    if(NOT EXISTS "${${file}}")
        message(FATAL_ERROR "BuildInstaller: ${file} does not exist: ${${file}}")
    endif()
endforeach()

execute_process(COMMAND "${MAKENSIS}" /VERSION OUTPUT_VARIABLE nsis_version OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT nsis_version MATCHES "^v3\\.")
    message(FATAL_ERROR "BuildInstaller: NSIS 3 is needed, ${MAKENSIS} is '${nsis_version}'")
endif()

set(work "${BINARY_DIR}/installer")
set(stage "${work}/stage")
file(REMOVE_RECURSE "${work}")
execute_process(
    COMMAND "${CMAKE_COMMAND}" --install "${BINARY_DIR}" --config "${CONFIG}" --component app --prefix "${stage}"
    OUTPUT_QUIET
    COMMAND_ERROR_IS_FATAL ANY)

# What the uninstaller removes: these files, then their folders once empty, deepest first.
file(GLOB_RECURSE files LIST_DIRECTORIES false RELATIVE "${stage}" "${stage}/*")
list(SORT files)
set(list_text "; Written by BuildInstaller.cmake: the files of GuitarCam ${VERSION}\n")
set(folders "")
foreach(file IN LISTS files)
    cmake_path(NATIVE_PATH file native)
    string(APPEND list_text "Delete \"$INSTDIR\\${native}\"\n")
    cmake_path(GET file PARENT_PATH folder)
    if(folder)
        list(APPEND folders "${folder}")
    endif()
endforeach()
list(REMOVE_DUPLICATES folders)
list(SORT folders ORDER DESCENDING)
foreach(folder IN LISTS folders)
    cmake_path(NATIVE_PATH folder native)
    string(APPEND list_text "RMDir \"$INSTDIR\\${native}\"\n")
endforeach()
file(WRITE "${work}/files.nsh" "${list_text}")

foreach(path stage ICON NSIS_LICENSE OUTFILE)
    cmake_path(NATIVE_PATH ${path} native_${path})
endforeach()
cmake_path(NATIVE_PATH work native_work)
execute_process(
    COMMAND "${MAKENSIS}" /V2 /INPUTCHARSET UTF8
        "/DVERSION=${VERSION}"
        "/DSTAGE=${native_stage}"
        "/DFILES=${native_work}\\files.nsh"
        "/DICON=${native_ICON}"
        "/DNSIS_LICENSE=${native_NSIS_LICENSE}"
        "/DOUTFILE=${native_OUTFILE}"
        "${SCRIPT}"
    COMMAND_ERROR_IS_FATAL ANY)
message(STATUS "Installer: ${OUTFILE}")
