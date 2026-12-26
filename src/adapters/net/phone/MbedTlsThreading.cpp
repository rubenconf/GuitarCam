// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/net/phone/MbedTlsThreading.h"

#include <mbedtls/threading.h>
#include <psa/crypto.h>

#include <exception>
#include <memory>
#include <mutex>
#include <new>

namespace gc::adapters {

namespace {

std::mutex* native(const mbedtls_threading_mutex_t* mutex)
{
    return mutex != nullptr ? static_cast<std::mutex*>(mutex->handle) : nullptr;
}

void create(mbedtls_threading_mutex_t* mutex)
{
    mutex->handle = std::unique_ptr<std::mutex>(new (std::nothrow) std::mutex).release();
}

void destroy(mbedtls_threading_mutex_t* mutex)
{
    const std::unique_ptr<std::mutex> owned{native(mutex)};
    if (mutex != nullptr) {
        mutex->handle = nullptr;
    }
}

int lock(mbedtls_threading_mutex_t* mutex)
{
    auto* const target = native(mutex);
    if (target == nullptr) {
        return MBEDTLS_ERR_THREADING_MUTEX_ERROR;
    }
    try {
        target->lock();
    } catch (const std::exception&) {
        return MBEDTLS_ERR_THREADING_MUTEX_ERROR;
    }
    return 0;
}

int unlock(mbedtls_threading_mutex_t* mutex)
{
    auto* const target = native(mutex);
    if (target == nullptr) {
        return MBEDTLS_ERR_THREADING_MUTEX_ERROR;
    }
    target->unlock();
    return 0;
}

} // namespace

bool startMbedTls()
{
    // Never freed: Mbed TLS is used until the process ends.
    static const bool started = [] {
        mbedtls_threading_set_alt(create, destroy, lock, unlock);
        return psa_crypto_init() == PSA_SUCCESS;
    }();
    return started;
}

} // namespace gc::adapters
