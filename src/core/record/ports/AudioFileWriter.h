// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"

#include <cstddef>
#include <filesystem>
#include <memory>
#include <span>

namespace gc::record {

/// Driven port: one audio file being written (a take's WAV stem: 24-bit PCM at the device rate).
/// Used by one thread at a time.
class AudioFileWriter {
public:
    AudioFileWriter() = default;
    AudioFileWriter(const AudioFileWriter&) = delete;
    AudioFileWriter& operator=(const AudioFileWriter&) = delete;
    AudioFileWriter(AudioFileWriter&&) = delete;
    AudioFileWriter& operator=(AudioFileWriter&&) = delete;
    virtual ~AudioFileWriter() = default;

    /// Writes `frames` frames: `left` only for a mono file, `left` and `right` for stereo. Fails when the disk is full
    /// or the file cannot be written.
    virtual Expected<void> write(std::span<const float> left, std::span<const float> right) = 0;
    /// Brings the file's header up to date, so the samples written so far survive a crash.
    virtual Expected<void> flush() = 0;
};

/// Driven port: creates audio files.
class AudioFileWriters {
public:
    AudioFileWriters() = default;
    AudioFileWriters(const AudioFileWriters&) = delete;
    AudioFileWriters& operator=(const AudioFileWriters&) = delete;
    AudioFileWriters(AudioFileWriters&&) = delete;
    AudioFileWriters& operator=(AudioFileWriters&&) = delete;
    virtual ~AudioFileWriters() = default;

    /// Creates (or replaces) a 24-bit WAV file with `channels` channels (1 or 2) at `sampleRate`. The file is complete
    /// when the writer is destroyed.
    [[nodiscard]] virtual Expected<std::unique_ptr<AudioFileWriter>> createWav(
        const std::filesystem::path& file, double sampleRate, int channels) = 0;
};

} // namespace gc::record
