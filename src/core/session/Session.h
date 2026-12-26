// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/session/Document.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace gc::session {

/// What the player set up, stored as document "session". Values are plain data; the
/// application turns them into engine settings.
struct Session {
    static constexpr std::string_view documentName = "session";
    static constexpr int schemaVersion =
        2; ///< 2 added the plugin chain. What a file lacks (plugins, backing) loads empty

    /// One plugin of the track's chain: how to find it again, whether it is bypassed, and its own state (base64).
    struct Plugin {
        std::string id;
        std::string name;
        std::string vendor;
        std::string version;
        std::string format;
        std::string file;
        std::string hostData;
        bool bypassed{false};
        std::string state;

        bool operator==(const Plugin&) const = default;
    };

    struct Track {
        /// Input channels: "none", "mono <channel>" or "stereo <left> <right>" (0-based device inputs).
        std::string input{"none"};
        float gainDb{0.0F};
        bool muted{false};
        std::vector<Plugin> plugins; ///< in processing order

        bool operator==(const Track&) const = default;
    };

    struct Monitor {
        float gainDb{0.0F};
        std::uint16_t outputLeft{0};
        std::uint16_t outputRight{1};

        bool operator==(const Monitor&) const = default;
    };

    /// The backing track: a track whose source is a song, not an input.
    struct Backing {
        std::string file; ///< UTF-8 path; empty: none
        double playheadSeconds{0.0};
        Track track; ///< its volume, mute and plugins

        bool operator==(const Backing&) const = default;
    };

    Track track;
    Backing backing;
    Monitor monitor;

    bool operator==(const Session&) const = default;
};

[[nodiscard]] Document toDocument(const Session& session);
/// Fails when the document is not a session document of the current schema version. Values that do not parse
/// keep their defaults.
[[nodiscard]] Expected<Session> sessionFromDocument(const Document& document);

} // namespace gc::session
