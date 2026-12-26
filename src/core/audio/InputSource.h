// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/ports/AudioCallback.h"

#include <cstddef>
#include <cstdint>
#include <span>

namespace gc::audio {

/// Which device inputs feed a track: none, one channel (heard in the centre) or a stereo pair.
/// Channels are indices into the device's active inputs.
struct InputSource {
    enum class Kind : std::uint8_t {
        None,   ///< silence: a new track listens to nothing until the user picks an input
        Mono,   ///< `left` only, copied to both sides
        Stereo, ///< `left` and `right`
    };

    Kind kind{Kind::None};
    std::uint16_t left{0};
    std::uint16_t right{0};

    [[nodiscard]] static constexpr InputSource none() noexcept { return {}; }
    [[nodiscard]] static constexpr InputSource mono(std::uint16_t channel) noexcept
    {
        return {.kind = Kind::Mono, .left = channel, .right = channel};
    }
    [[nodiscard]] static constexpr InputSource stereo(std::uint16_t leftChannel, std::uint16_t rightChannel) noexcept
    {
        return {.kind = Kind::Stereo, .left = leftChannel, .right = rightChannel};
    }

    /// One 64-bit word, so the main thread can hand a source to the audio thread through one atomic.
    [[nodiscard]] constexpr std::uint64_t pack() const noexcept
    {
        return static_cast<std::uint64_t>(kind) | (static_cast<std::uint64_t>(left) << 8U) |
            (static_cast<std::uint64_t>(right) << 24U);
    }
    [[nodiscard]] static constexpr InputSource unpack(std::uint64_t packed) noexcept
    {
        return {.kind = static_cast<Kind>(packed & 0xFFU),
            .left = static_cast<std::uint16_t>((packed >> 8U) & 0xFFFFU),
            .right = static_cast<std::uint16_t>((packed >> 24U) & 0xFFFFU)};
    }

    bool operator==(const InputSource&) const = default;
};

/// Fills `left` and `right` (each `io.frames` long) from the inputs `source` names. A channel the device does
/// not have gives silence, so a choice survives a device with fewer inputs. Real-time safe.
void renderInput(const InputSource& source, std::span<const float* const> inputs, std::span<float> left,
    std::span<float> right) noexcept;

} // namespace gc::audio
