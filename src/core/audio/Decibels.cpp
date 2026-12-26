// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/Decibels.h"

#include <algorithm>
#include <cmath>

namespace gc::audio {

float dbToGain(float db) noexcept
{
    return db <= silenceDb ? 0.0F : std::pow(10.0F, db / 20.0F);
}

float gainToDb(float gain) noexcept
{
    return gain <= 0.0F ? silenceDb : std::max(silenceDb, 20.0F * std::log10(gain));
}

} // namespace gc::audio
