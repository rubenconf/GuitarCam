// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/MeterBallistics.h"

#include "core/audio/Decibels.h"

#include <algorithm>

namespace gc::application {

MeterReading MeterBallistics::update(float peak, double elapsedSeconds)
{
    const float peakDb = std::max(floorDb, audio::gainToDb(peak));
    const auto fall = static_cast<float>(decayDbPerSecond * elapsedSeconds);
    reading_.levelDb = std::max(peakDb, reading_.levelDb - fall); // peakDb is never below floorDb

    sinceHold_ += elapsedSeconds;
    if (peakDb >= reading_.holdDb || sinceHold_ >= holdSeconds) {
        reading_.holdDb = peakDb >= reading_.holdDb ? peakDb : reading_.levelDb;
        sinceHold_ = 0.0;
    }

    sinceClip_ = peak >= 1.0F ? 0.0 : sinceClip_ + elapsedSeconds;
    reading_.clipped = sinceClip_ < clipSeconds;
    return reading_;
}

} // namespace gc::application
