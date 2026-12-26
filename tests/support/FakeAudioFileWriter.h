// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/ports/AudioFileWriter.h"

#include <atomic>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace gc::test {

/// What a fake audio file received; shared with the test so it outlives the writer.
struct FakeAudioFile {
    std::filesystem::path path;
    double sampleRate{0.0};
    int channels{0};
    std::vector<float> left;
    std::vector<float> right;
    int flushes{0};
    bool completed{false}; ///< the writer was destroyed
    /// Writes fail once this many frames are in the file (a full disk).
    std::optional<std::size_t> failAfterFrames;
    mutable std::mutex mutex;

    [[nodiscard]] std::size_t frames() const
    {
        const std::scoped_lock lock{mutex};
        return left.size();
    }
};

class FakeAudioFileWriter final : public record::AudioFileWriter {
public:
    explicit FakeAudioFileWriter(std::shared_ptr<FakeAudioFile> file)
        : file_(std::move(file))
    {}
    FakeAudioFileWriter(const FakeAudioFileWriter&) = delete;
    FakeAudioFileWriter& operator=(const FakeAudioFileWriter&) = delete;
    FakeAudioFileWriter(FakeAudioFileWriter&&) = delete;
    FakeAudioFileWriter& operator=(FakeAudioFileWriter&&) = delete;
    ~FakeAudioFileWriter() override
    {
        const std::scoped_lock lock{file_->mutex};
        file_->completed = true;
    }

    Expected<void> write(std::span<const float> left, std::span<const float> right) override
    {
        const std::scoped_lock lock{file_->mutex};
        if (file_->failAfterFrames && file_->left.size() + left.size() > *file_->failAfterFrames) {
            return std::unexpected(Error{.code = ErrorCode::ResourceExhausted, .message = "disk full", .context = {}});
        }
        file_->left.insert(file_->left.end(), left.begin(), left.end());
        file_->right.insert(file_->right.end(), right.begin(), right.end());
        return {};
    }

    Expected<void> flush() override
    {
        const std::scoped_lock lock{file_->mutex};
        ++file_->flushes;
        return {};
    }

private:
    std::shared_ptr<FakeAudioFile> file_;
};

/// Creates fake files and keeps them for the test to inspect.
class FakeAudioFileWriters final : public record::AudioFileWriters {
public:
    [[nodiscard]] Expected<std::unique_ptr<record::AudioFileWriter>> createWav(
        const std::filesystem::path& file, double sampleRate, int channels) override
    {
        auto created = std::make_shared<FakeAudioFile>();
        created->path = file;
        created->sampleRate = sampleRate;
        created->channels = channels;
        files.push_back(created);
        return std::make_unique<FakeAudioFileWriter>(std::move(created));
    }

    std::vector<std::shared_ptr<FakeAudioFile>> files;
};

} // namespace gc::test
