// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/ports/InstanceLock.h"

#include <memory>
#include <string_view>

namespace gc::adapters {

/// `InstanceLock` on a named `juce::InterProcessLock`: a lock file under /var/tmp on Linux,
/// a named mutex on Windows. The operating system releases it when the process ends, also on a crash.
class JuceInstanceLock final : public application::InstanceLock {
public:
    explicit JuceInstanceLock(std::string_view name);
    JuceInstanceLock(const JuceInstanceLock&) = delete;
    JuceInstanceLock& operator=(const JuceInstanceLock&) = delete;
    JuceInstanceLock(JuceInstanceLock&&) = delete;
    JuceInstanceLock& operator=(JuceInstanceLock&&) = delete;
    ~JuceInstanceLock() override;

    [[nodiscard]] bool tryAcquire() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gc::adapters
