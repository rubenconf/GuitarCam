// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/ffmpeg/capture/DshowFrameRate.h"

#include <cstdint>
#include <format>

namespace gc::adapters {

std::string dshowFrameRate(const video::FrameRate& rate)
{
    if (rate.numerator == 0) {
        return "0"; // FFmpeg refuses it as an invalid argument
    }
    // DirectShow counts frame durations in 100 ns units. FFmpeg approximates the option with a small fraction and then
    // truncates it to such a duration, so the exact rate can end one unit short, outside the camera's range ("Could not
    // set video options"). Aiming at the middle of the unit leaves room for the approximation.
    constexpr std::int64_t unitsPerSecond = 10'000'000;
    const std::int64_t duration = unitsPerSecond * rate.denominator / rate.numerator;
    return std::format("{:.12f}", static_cast<double>(unitsPerSecond) / (static_cast<double>(duration) + 0.5));
}

} // namespace gc::adapters
