// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/SyncModel.h"

#include <cmath>

namespace gc::record {

std::int64_t toSamples(double milliseconds, double sampleRate)
{
    return std::llround(milliseconds * sampleRate / 1'000.0);
}

StreamDelays streamDelays(const Latencies& latencies, const SyncOffsets& offsets, double sampleRate)
{
    const std::int64_t instrumentOffset = toSamples(offsets.instrumentMs, sampleRate);
    const std::int64_t roundTrip = latencies.output + latencies.input;
    return {.backing = 0,
        .instrument = roundTrip + latencies.chain + instrumentOffset,
        .instrumentDry = roundTrip + instrumentOffset,
        .video = latencies.output + toSamples(offsets.cameraMs, sampleRate)};
}

} // namespace gc::record
