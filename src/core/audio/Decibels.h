// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace gc::audio {

/// Level at and below which a gain is treated as silence: the bottom of faders ("-inf") and meters.
inline constexpr float silenceDb = -60.0F;

/// Linear gain for `db` decibels; `silenceDb` or less gives 0.
[[nodiscard]] float dbToGain(float db) noexcept;
/// Decibels for a linear `gain`; 0 (or less) gives `silenceDb`.
[[nodiscard]] float gainToDb(float gain) noexcept;

} // namespace gc::audio
