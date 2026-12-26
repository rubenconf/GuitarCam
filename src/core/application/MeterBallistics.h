// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/Decibels.h"

namespace gc::application {

/// What a level meter shows for one channel.
struct MeterReading {
    float levelDb{audio::silenceDb}; ///< bar: rises at once, falls at `decayDbPerSecond`
    float holdDb{audio::silenceDb};  ///< peak-hold mark: the highest level of the last `holdSeconds`
    bool clipped{false};             ///< a sample reached full scale in the last `clipSeconds`

    bool operator==(const MeterReading&) const = default;
};

/// Turns the peaks the engine measures into a meter a player can read from a distance: instant attack,
/// steady fall, a peak-hold mark and a clip indicator that stays long enough to be seen. Main thread.
class MeterBallistics {
public:
    static constexpr float floorDb = audio::silenceDb; ///< the bottom of the meter scale
    static constexpr float decayDbPerSecond = 24.0F;
    static constexpr double holdSeconds = 1.5;
    static constexpr double clipSeconds = 2.0;

    /// Takes the linear `peak` measured over the last `elapsedSeconds` and returns the new reading.
    MeterReading update(float peak, double elapsedSeconds);

private:
    MeterReading reading_{.levelDb = floorDb, .holdDb = floorDb, .clipped = false};
    double sinceHold_{0.0};
    double sinceClip_{clipSeconds};
};

} // namespace gc::application
