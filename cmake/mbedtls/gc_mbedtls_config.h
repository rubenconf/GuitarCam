// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Added to the default configuration of Mbed TLS (MBEDTLS_USER_CONFIG_FILE).

#pragma once

// The phone server answers several connections at once. Mbed TLS has no threads of its own on Windows, so it uses the
// mutexes GuitarCam gives it, on every platform (threading_alt.h).
#define MBEDTLS_THREADING_C
#define MBEDTLS_THREADING_ALT
