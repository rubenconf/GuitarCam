// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "support/AllocationGuard.h"

#include <cstdlib>
#include <new>

// Replacements of the global allocation functions (allowed by [replacement.functions]). The aligned forms are
// not replaced: they keep the library's own matched pairs.
// NOLINTBEGIN(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-new-delete-overloads,cppcoreguidelines-avoid-non-const-global-variables)
// -- this file exists to replace operator new/delete with malloc/free, and the replacements can only reach
// per-thread state through globals.

namespace {

thread_local bool counting = false;
thread_local std::size_t counted = 0;

void* allocate(std::size_t size) noexcept
{
    if (counting) {
        ++counted;
    }
    return std::malloc(size == 0 ? 1 : size);
}

} // namespace

void* operator new(std::size_t size)
{
    if (void* memory = allocate(size)) {
        return memory;
    }
    throw std::bad_alloc{};
}

void* operator new[](std::size_t size)
{
    return ::operator new(size);
}

void* operator new(std::size_t size, const std::nothrow_t& /*tag*/) noexcept
{
    return allocate(size);
}

void* operator new[](std::size_t size, const std::nothrow_t& /*tag*/) noexcept
{
    return allocate(size);
}

void operator delete(void* memory) noexcept
{
    std::free(memory);
}

void operator delete[](void* memory) noexcept
{
    std::free(memory);
}

void operator delete(void* memory, std::size_t /*size*/) noexcept
{
    std::free(memory);
}

void operator delete[](void* memory, std::size_t /*size*/) noexcept
{
    std::free(memory);
}

void operator delete(void* memory, const std::nothrow_t& /*tag*/) noexcept
{
    std::free(memory);
}

void operator delete[](void* memory, const std::nothrow_t& /*tag*/) noexcept
{
    std::free(memory);
}

// NOLINTEND(cppcoreguidelines-no-malloc,cppcoreguidelines-owning-memory,misc-new-delete-overloads,cppcoreguidelines-avoid-non-const-global-variables)

namespace gc::test {

AllocationGuard::AllocationGuard() noexcept
{
    counted = 0;
    counting = true;
}

AllocationGuard::~AllocationGuard()
{
    counting = false;
}

// A member (not static) so the count is read through a live guard.
// NOLINTNEXTLINE(readability-convert-member-functions-to-static)
std::size_t AllocationGuard::allocations() const noexcept
{
    return counted;
}

} // namespace gc::test
