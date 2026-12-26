// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/audio_files/JuceAudioFileWriters.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <array>
#include <utility>

namespace gc::adapters {

namespace {

constexpr int bitsPerSample = 24;

class JuceWavWriter final : public record::AudioFileWriter {
public:
    JuceWavWriter(std::unique_ptr<::juce::AudioFormatWriter> writer, std::string file)
        : writer_(std::move(writer))
        , file_(std::move(file))
    {}

    Expected<void> write(std::span<const float> left, std::span<const float> right) override
    {
        const std::array<const float*, 2> channels{left.data(), right.data()};
        const int count = right.empty() ? 1 : 2;
        if (!writer_->writeFromFloatArrays(channels.data(), count, static_cast<int>(left.size()))) {
            return std::unexpected(Error{.code = ErrorCode::ResourceExhausted,
                .message = "Could not write the audio file (is the disk full?)",
                .context = file_});
        }
        return {};
    }

    Expected<void> flush() override
    {
        if (!writer_->flush()) {
            return std::unexpected(
                Error{.code = ErrorCode::Unavailable, .message = "Could not update the audio file", .context = file_});
        }
        return {};
    }

private:
    std::unique_ptr<::juce::AudioFormatWriter> writer_;
    std::string file_;
};

} // namespace

Expected<std::unique_ptr<record::AudioFileWriter>> JuceAudioFileWriters::createWav(
    const std::filesystem::path& file, double sampleRate, int channels)
{
    const ::juce::File target{::juce::String{file.u8string().c_str()}};
    const std::string name = file.filename().string();
    if (const auto created = target.getParentDirectory().createDirectory(); created.failed()) {
        return std::unexpected(Error{.code = ErrorCode::PermissionDenied,
            .message = "Could not create the take folder: " + created.getErrorMessage().toStdString(),
            .context = name});
    }
    std::unique_ptr<::juce::OutputStream> stream = std::make_unique<::juce::FileOutputStream>(target);
    if (auto* fileStream = dynamic_cast<::juce::FileOutputStream*>(stream.get());
        fileStream->failedToOpen() || !fileStream->setPosition(0) || !fileStream->truncate()) {
        return std::unexpected(Error{.code = ErrorCode::PermissionDenied,
            .message = "Could not create the audio file: " + fileStream->getStatus().getErrorMessage().toStdString(),
            .context = name});
    }
    const auto options = ::juce::AudioFormatWriterOptions{}
                             .withSampleRate(sampleRate)
                             .withNumChannels(channels)
                             .withBitsPerSample(bitsPerSample);
    ::juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor(stream, options);
    if (writer == nullptr) {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
            .message = "This audio format cannot be written as WAV",
            .context = name + " @ " + std::to_string(sampleRate) + " Hz, " + std::to_string(channels) + " ch"});
    }
    return std::make_unique<JuceWavWriter>(std::move(writer), name);
}

} // namespace gc::adapters
