// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/Chain.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace gc::audio {

void Chain::process(std::span<float> left, std::span<float> right) const noexcept
{
    const auto frames = std::min(left.size(), right.size());
    const std::array<float*, 2> stereo{left.data(), right.data()};
    for (const auto& slot : slots_) {
        if (slot.bypassed->load(std::memory_order_relaxed)) {
            continue;
        }
        if (slot.processor->channels() >= 2) {
            slot.processor->process(stereo, frames);
            continue;
        }
        for (std::size_t i = 0; i < frames; ++i) {
            left[i] = 0.5F * (left[i] + right[i]); // a mono source has left == right: unchanged
        }
        slot.processor->process(std::span{stereo}.first(1), frames);
        std::copy_n(left.begin(), frames, right.begin());
    }
}

} // namespace gc::audio
