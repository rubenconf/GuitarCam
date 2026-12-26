// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>

namespace gc::test {

/// Counts the global `operator new` calls made on the current thread while the guard is alive, to prove that
/// real-time code does not allocate. Works only in test executables that compile
/// `AllocationGuard.cpp`, which replaces the global allocation functions.
class AllocationGuard {
public:
    AllocationGuard() noexcept;
    AllocationGuard(const AllocationGuard&) = delete;
    AllocationGuard& operator=(const AllocationGuard&) = delete;
    AllocationGuard(AllocationGuard&&) = delete;
    AllocationGuard& operator=(AllocationGuard&&) = delete;
    ~AllocationGuard();

    [[nodiscard]] std::size_t allocations() const noexcept;
};

} // namespace gc::test
