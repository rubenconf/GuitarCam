// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/runtime/JuceInstanceLock.h"

#include <juce_core/juce_core.h>

namespace gc::adapters {

struct JuceInstanceLock::Impl {
    explicit Impl(std::string_view name)
        : lock(::juce::String::fromUTF8(name.data(), static_cast<int>(name.size())))
    {}

    ::juce::InterProcessLock lock;
    bool held{false};
};

JuceInstanceLock::JuceInstanceLock(std::string_view name)
    : impl_(std::make_unique<Impl>(name))
{}

JuceInstanceLock::~JuceInstanceLock()
{
    if (impl_->held) {
        impl_->lock.exit();
    }
}

bool JuceInstanceLock::tryAcquire()
{
    if (!impl_->held) {
        impl_->held = impl_->lock.enter(0);
    }
    return impl_->held;
}

} // namespace gc::adapters
