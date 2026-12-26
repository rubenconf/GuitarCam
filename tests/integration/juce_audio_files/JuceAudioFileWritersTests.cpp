// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The WAV writer against real files: format, content, crash safety (a flushed file reads back while still open), and
// errors.

#include "adapters/juce/audio_files/JuceAudioFileWriters.h"

#include "support/TemporaryDirectory.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <memory>
#include <vector>

namespace {

std::unique_ptr<juce::AudioFormatReader> readWav(const std::filesystem::path& path)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats(); // WAV first
    return std::unique_ptr<juce::AudioFormatReader>{
        formats.createReaderFor(juce::File{juce::String{path.u8string().c_str()}})};
}

} // namespace

TEST_CASE("A stereo stem is a 24-bit WAV at the device rate with the samples written", "[juce_audio_files]")
{
    const gc::test::TemporaryDirectory temporary;
    // A folder that does not exist yet, with a non-ASCII name (u+00F1).
    const auto path = temporary.path() / std::filesystem::path{u8"toma-\u00f1"} / "instrument.wav";
    gc::adapters::JuceAudioFileWriters writers;
    {
        auto writer = writers.createWav(path, 44'100.0, 2);
        REQUIRE(writer.has_value());
        std::vector<float> left(1'000);
        std::vector<float> right(1'000);
        for (std::size_t i = 0; i < left.size(); ++i) {
            left[i] = static_cast<float>(i) / 1'000.0F;
            right[i] = -0.5F;
        }
        REQUIRE((*writer)->write(left, right).has_value());
        REQUIRE((*writer)->write(left, right).has_value());
    }

    const auto reader = readWav(path);
    REQUIRE(reader != nullptr);
    CHECK(reader->sampleRate == 44'100.0);
    CHECK(reader->bitsPerSample == 24);
    CHECK(reader->numChannels == 2);
    CHECK(reader->lengthInSamples == 2'000);
    juce::AudioBuffer<float> samples{2, 2'000};
    REQUIRE(reader->read(&samples, 0, 2'000, 0, true, true));
    CHECK(samples.getSample(0, 1'500) == Catch::Approx(0.5).margin(1e-6));
    CHECK(samples.getSample(1, 1'999) == Catch::Approx(-0.5).margin(1e-6));
}

TEST_CASE("A mono stem has one channel", "[juce_audio_files]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto path = temporary.path() / "instrument_dry.wav";
    gc::adapters::JuceAudioFileWriters writers;
    {
        auto writer = writers.createWav(path, 48'000.0, 1);
        REQUIRE(writer.has_value());
        const std::vector<float> left(480, 0.25F);
        REQUIRE((*writer)->write(left, {}).has_value());
    }
    const auto reader = readWav(path);
    REQUIRE(reader != nullptr);
    CHECK(reader->numChannels == 1);
    CHECK(reader->lengthInSamples == 480);
}

TEST_CASE("After a flush the file already reads back while still being written", "[juce_audio_files]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto path = temporary.path() / "instrument.wav";
    gc::adapters::JuceAudioFileWriters writers;
    auto writer = writers.createWav(path, 48'000.0, 2);
    REQUIRE(writer.has_value());
    const std::vector<float> samples(4'800, 0.1F);
    REQUIRE((*writer)->write(samples, samples).has_value());
    REQUIRE((*writer)->flush().has_value());

    // As if the app had died now: the header already describes the samples.
    const auto reader = readWav(path);
    REQUIRE(reader != nullptr);
    CHECK(reader->lengthInSamples == 4'800);
}

TEST_CASE("A file that cannot be created is an error, not a crash", "[juce_audio_files]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto blocker = temporary.path() / "not-a-folder";
    juce::File{juce::String{blocker.u8string().c_str()}}.replaceWithText("x");
    gc::adapters::JuceAudioFileWriters writers;
    const auto writer = writers.createWav(blocker / "instrument.wav", 48'000.0, 2);
    REQUIRE_FALSE(writer.has_value());
    CHECK(writer.error().code == gc::ErrorCode::PermissionDenied);
}
