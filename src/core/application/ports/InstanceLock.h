// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace gc::application {

/// Driven port: a lock held by at most one GuitarCam process on this computer.
/// The lock is released when the implementation is destroyed or its process ends. Main thread only.
class InstanceLock {
public:
    InstanceLock() = default;
    InstanceLock(const InstanceLock&) = delete;
    InstanceLock& operator=(const InstanceLock&) = delete;
    InstanceLock(InstanceLock&&) = delete;
    InstanceLock& operator=(InstanceLock&&) = delete;
    virtual ~InstanceLock() = default;

    /// Takes the lock without waiting. Returns false if another process holds it.
    [[nodiscard]] virtual bool tryAcquire() = 0;
};

} // namespace gc::application
