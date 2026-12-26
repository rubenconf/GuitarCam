// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/ports/PhoneServer.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace gc::adapters {

/// `PhoneServer` as a small HTTPS server inside the app: it serves the phone page and turns its requests into calls to
/// the session. It listens only on this PC's address in the local network, answers only to addresses of such a network,
/// and only with the key in the page's address, which is new every time. It writes nothing but its certificate.
class PhoneHttpServer final : public video::PhoneServer {
public:
    struct Options {
        std::filesystem::path certificateFolder;
        std::optional<std::string> address; ///< instead of finding this PC's out
        int port{48'443};                   ///< another one is used when it is taken; 0: any
    };

    explicit PhoneHttpServer(Options options);
    PhoneHttpServer(const PhoneHttpServer&) = delete;
    PhoneHttpServer& operator=(const PhoneHttpServer&) = delete;
    PhoneHttpServer(PhoneHttpServer&&) = delete;
    PhoneHttpServer& operator=(PhoneHttpServer&&) = delete;
    ~PhoneHttpServer() override;

    Expected<video::PhoneAddress> start(video::PhoneSession& session) override;
    void stop() override;

private:
    struct Running;

    Options options_;
    std::unique_ptr<Running> running_;
};

} // namespace gc::adapters
