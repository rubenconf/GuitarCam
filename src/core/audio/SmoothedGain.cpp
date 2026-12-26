// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/SmoothedGain.h"

#include <algorithm>
#include <cmath>

namespace gc::audio {

SmoothedGain::SmoothedGain(float initial) noexcept
    : current_(initial)
    , target_(initial)
{}

void SmoothedGain::prepare(double sampleRate) noexcept
{
    rampFrames_ = std::max<std::size_t>(1, static_cast<std::size_t>(std::lround(sampleRate * rampSeconds)));
    current_ = target_;
    remaining_ = 0;
}

void SmoothedGain::apply(float target, std::span<float> left, std::span<float> right) noexcept
{
    if (target != target_) {
        target_ = target;
        remaining_ = rampFrames_;
        step_ = (target_ - current_) / static_cast<float>(rampFrames_);
    }
    for (std::size_t i = 0; i < left.size(); ++i) {
        if (remaining_ > 0) {
            --remaining_;
            current_ = remaining_ == 0 ? target_ : current_ + step_;
        }
        left[i] *= current_;
        right[i] *= current_;
    }
}

} // namespace gc::audio
