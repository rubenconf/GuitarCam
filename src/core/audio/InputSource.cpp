// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/InputSource.h"

#include <algorithm>

namespace gc::audio {

namespace {

void copyChannel(std::span<const float* const> inputs, std::size_t channel, std::span<float> destination) noexcept
{
    if (channel < inputs.size() && inputs[channel] != nullptr) {
        std::copy_n(inputs[channel], destination.size(), destination.begin());
    } else {
        std::ranges::fill(destination, 0.0F);
    }
}

} // namespace

void renderInput(const InputSource& source, std::span<const float* const> inputs, std::span<float> left,
    std::span<float> right) noexcept
{
    switch (source.kind) {
    case InputSource::Kind::Mono:
        copyChannel(inputs, source.left, left);
        std::ranges::copy(left, right.begin());
        return;
    case InputSource::Kind::Stereo:
        copyChannel(inputs, source.left, left);
        copyChannel(inputs, source.right, right);
        return;
    case InputSource::Kind::None: break;
    }
    std::ranges::fill(left, 0.0F);
    std::ranges::fill(right, 0.0F);
}

} // namespace gc::audio
