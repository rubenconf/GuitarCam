# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# gc_net_phone: the local HTTPS server a phone connects to when it is the camera, and the page it serves.
gc_add_embedded_file(gc_phone_page
    HEADER PhonePage.h
    NAMESPACE gc::adapters
    SYMBOL phonePage
    FILE "${PROJECT_SOURCE_DIR}/resources/phone/camera.html")

gc_add_adapter(gc_net_phone
    SOURCES
        Certificate.h
        Certificate.cpp
        LocalAddress.h
        LocalAddress.cpp
        MbedTlsThreading.h
        MbedTlsThreading.cpp
        PhoneHttpServer.h
        PhoneHttpServer.cpp
        PhoneMessages.h
        PhoneMessages.cpp
    PORTS_OF
        gc_video
    USES
        gc_net
    RESOURCES
        gc_phone_page)
