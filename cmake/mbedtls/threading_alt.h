// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The mutex of Mbed TLS, made of a std::mutex (MbedTlsThreading.cpp). Read by C and C++.

#pragma once

typedef struct mbedtls_threading_mutex_t {
    void* handle;
} mbedtls_threading_mutex_t;
