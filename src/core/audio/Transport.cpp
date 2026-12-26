// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/Transport.h"

namespace gc::audio {

bool Transport::handle(TransportEvent event) noexcept
{
    const auto next = [&]() -> TransportState {
        switch (state_) {
        case TransportState::Stopped: return event == TransportEvent::Record ? TransportState::Recording : state_;
        case TransportState::Recording:
            return event == TransportEvent::Stop || event == TransportEvent::DeviceLost ? TransportState::Stopping
                                                                                        : state_;
        case TransportState::Stopping: return event == TransportEvent::FilesComplete ? TransportState::Stopped : state_;
        }
        return state_;
    }();
    if (next == state_) {
        return false;
    }
    state_ = next;
    return true;
}

} // namespace gc::audio
