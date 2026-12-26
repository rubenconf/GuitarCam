// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>

namespace gc::audio {

enum class TransportState : std::uint8_t {
    Stopped,
    Recording,
    Stopping, ///< the take has ended: its files are being completed, a phone may still send its video; a new
              ///< take waits for that (seconds), not for the final video, which is made in the background
};

/// What may happen to the transport.
enum class TransportEvent : std::uint8_t {
    Record,        ///< the player pressed Record (or `R`) while stopped
    Stop,          ///< the player pressed Stop (or `R`) while recording
    DeviceLost,    ///< the audio device stopped while recording: the take ends at the last block
    FilesComplete, ///< the take's files are complete (or there was nothing to keep)
};

/// The transport state machine: pure, no threads; the application drives it and the engine only
/// executes what it decides. Main thread only.
class Transport {
public:
    /// Applies `event`; false (and no change) when the event does not apply in the current state.
    bool handle(TransportEvent event) noexcept;

    [[nodiscard]] TransportState state() const noexcept { return state_; }
    /// Device, camera and chain structure may change only outside a take; faders, mute, bypass and editors always.
    [[nodiscard]] bool structuralChangesAllowed() const noexcept { return state_ != TransportState::Recording; }
    /// A take can start once the files of the previous one are complete.
    [[nodiscard]] bool canRecord() const noexcept { return state_ == TransportState::Stopped; }

private:
    TransportState state_{TransportState::Stopped};
};

} // namespace gc::audio
