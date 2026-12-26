// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/video/PhoneSession.h"

#include <cstddef>
#include <string>
#include <vector>

namespace gc::video {

/// A QR code as squares, row by row, without the white border around it.
struct QrCode {
    std::size_t size{0}; ///< squares per side
    std::vector<bool> dark;

    bool operator==(const QrCode&) const = default;
};

/// Where the phone finds the page that makes it the camera.
struct PhoneAddress {
    std::string url;
    QrCode code; ///< of `url`

    bool operator==(const PhoneAddress&) const = default;
};

/// Driven port: lets a phone on the same network reach a `PhoneSession`. Main thread.
class PhoneServer {
public:
    PhoneServer() = default;
    PhoneServer(const PhoneServer&) = delete;
    PhoneServer& operator=(const PhoneServer&) = delete;
    PhoneServer(PhoneServer&&) = delete;
    PhoneServer& operator=(PhoneServer&&) = delete;
    virtual ~PhoneServer() = default;

    /// Serves `session` until `stop`; only who has the address it returns may use it. FailedPrecondition when the PC is
    /// in no network, Unavailable when the network refuses the server.
    virtual Expected<PhoneAddress> start(PhoneSession& session) = 0;
    /// Nobody is served any more once this returns. The session must have ended, so that no request is still waiting.
    virtual void stop() = 0;
};

} // namespace gc::video
