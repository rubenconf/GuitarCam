// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <vector>

namespace gc::audio {

/// A whole song in memory at the device rate: both sides have the same length; a mono file has the same
/// signal on both. Not changed once the engine has it.
struct BackingAudio {
    double sampleRate{0.0};
    std::vector<float> left;
    std::vector<float> right;
};

} // namespace gc::audio
