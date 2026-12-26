// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/FinalizePlan.h"

#include <algorithm>
#include <cstdint>

namespace gc::record {

std::optional<FinalizePlan> planFinalize(const FinalizeRequest& request)
{
    if (request.mix.empty()) {
        return std::nullopt;
    }
    // The stream every other one lines up with, and where its time 0 sits on its own index. FFmpeg starts each input at
    // its first timestamp, so the video's time 0 is its first frame (the first of the take, after the cut).
    std::int64_t reference = request.mix.back().delay;
    FinalizePlan plan{.sampleRate = request.sampleRate, .video = request.video, .mix = {}, .output = request.output};
    if (plan.video) {
        plan.video->leadIn = std::max<std::int64_t>(0, -plan.video->firstPosition);
        reference = plan.video->delay - plan.video->firstPosition - plan.video->leadIn;
    }
    for (const auto& stem : request.mix) {
        // The event at take time τ is at τ + D in the stem and at τ + reference in the output.
        plan.mix.push_back({.file = stem.file, .shift = reference - stem.delay});
    }
    return plan;
}

} // namespace gc::record
