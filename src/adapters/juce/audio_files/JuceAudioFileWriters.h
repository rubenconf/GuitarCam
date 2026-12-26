// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/ports/AudioFileWriter.h"

namespace gc::adapters {

/// `AudioFileWriters` with JUCE's WAV writer: 24-bit integer PCM, RF64 past 4 GiB. Each flush rewrites
/// the header in place, so the file is valid up to the last flush if the app dies.
class JuceAudioFileWriters final : public record::AudioFileWriters {
public:
    [[nodiscard]] Expected<std::unique_ptr<record::AudioFileWriter>> createWav(
        const std::filesystem::path& file, double sampleRate, int channels) override;
};

} // namespace gc::adapters
