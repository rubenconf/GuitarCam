// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/BackingAudio.h"
#include "core/base/Error.h"

#include <filesystem>
#include <stop_token>

namespace gc::audio {

/// Driven port: decodes the backing track's file (WAV, AIFF, FLAC, MP3, OGG).
class BackingLoader {
public:
    BackingLoader() = default;
    BackingLoader(const BackingLoader&) = delete;
    BackingLoader& operator=(const BackingLoader&) = delete;
    BackingLoader(BackingLoader&&) = delete;
    BackingLoader& operator=(BackingLoader&&) = delete;
    virtual ~BackingLoader() = default;

    /// Decodes the whole file, resampled to `sampleRate` (0 = the file's own rate). Blocks: call it off the main
    /// thread; `stop` ends it early (Cancelled). Fails with NotFound, PermissionDenied, InvalidArgument (not a song it
    /// can read), OutOfRange (too long) or ResourceExhausted (not enough memory).
    [[nodiscard]] virtual Expected<BackingAudio> load(
        const std::filesystem::path& file, double sampleRate, const std::stop_token& stop) const = 0;
};

} // namespace gc::audio
