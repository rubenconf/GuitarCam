# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# gc_os: the operating system's own services: camera enumeration, keeping the PC awake, child processes
# (reproc).
if(WIN32)
    set(gc_os_platform_sources OsCameraCatalogWindows.cpp OsPowerGuardWindows.cpp)
    set(gc_os_platform_libraries strmiids ole32 oleaut32)
else()
    set(gc_os_platform_sources OsCameraCatalogLinux.cpp OsPowerGuardLinux.cpp)
    set(gc_os_platform_libraries "")
endif()

gc_add_adapter(gc_os
    SOURCES
        OsCameraCatalog.h
        OsPowerGuard.h
        ChildProcess.h
        ChildProcess.cpp
        ${gc_os_platform_sources}
    PORTS_OF
        gc_video
        gc_application
    USES
        reproc
        ${gc_os_platform_libraries})
