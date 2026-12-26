// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>

namespace gc::record {

/// Latencies in samples at the device rate, captured when the take starts.
struct Latencies {
    std::int64_t output{0}; ///< `Lout`, driver-reported
    std::int64_t input{0};  ///< `Lin`, driver-reported
    std::int64_t chain{0};  ///< `Pi`, the instrument chain's plugin latency
};

/// The musician's manual corrections, in milliseconds (positive = the stream is late and is moved earlier).
struct SyncOffsets {
    double instrumentMs{0.0}; ///< `Oi`
    double cameraMs{0.0};     ///< `C`, for the camera of the take
};

/// How late each written stream is against what the musician heard, in samples (`D` in .github/CONTRIBUTING.md): the event the
/// musician performed at take time τ sits at index τ + D of the stream.
struct StreamDelays {
    std::int64_t backing{0};       ///< `Db`
    std::int64_t instrument{0};    ///< `Di`
    std::int64_t instrumentDry{0}; ///< `Dd`
    std::int64_t video{0};         ///< `Dv`

    bool operator==(const StreamDelays&) const = default;
};

/// The sync model: a pure function of the take's latencies and offsets.
[[nodiscard]] StreamDelays streamDelays(const Latencies& latencies, const SyncOffsets& offsets, double sampleRate);

/// Milliseconds as whole samples at `sampleRate`, rounded to the nearest.
[[nodiscard]] std::int64_t toSamples(double milliseconds, double sampleRate);

} // namespace gc::record
