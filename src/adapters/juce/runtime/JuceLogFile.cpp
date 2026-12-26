// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/runtime/JuceLogFile.h"

#include "adapters/juce/runtime/PathConversion.h"
#include "core/base/LogRotation.h"

#include <juce_core/juce_core.h>

#include <chrono>
#include <string>
#include <vector>

namespace gc::adapters {

namespace {

constexpr ::juce::int64 noSizeLimit = -1;

void deleteStaleLogs(const ::juce::File& directory, std::size_t sessionsToKeep)
{
    std::vector<std::string> names;
    for (const auto& entry : ::juce::RangedDirectoryIterator{directory, false, "*", ::juce::File::findFiles}) {
        names.push_back(entry.getFile().getFileName().toStdString());
    }
    for (const auto& name : staleLogFiles(names, sessionsToKeep)) {
        directory.getChildFile(::juce::String::fromUTF8(name.c_str())).deleteFile();
    }
}

::juce::File createSessionFile(const std::filesystem::path& directory, std::size_t sessionsToKeep)
{
    const auto folder = toFile(directory);
    folder.createDirectory();
    deleteStaleLogs(folder, sessionsToKeep);
    return folder.getChildFile(::juce::String{logFileName(std::chrono::system_clock::now())});
}

} // namespace

struct JuceLogFile::Impl {
    Impl(const std::filesystem::path& directory, std::string_view welcome, std::size_t sessionsToKeep)
        : logger(createSessionFile(directory, sessionsToKeep),
              ::juce::String::fromUTF8(welcome.data(), static_cast<int>(welcome.size())), noSizeLimit)
    {}

    ::juce::FileLogger logger;
};

JuceLogFile::JuceLogFile(const std::filesystem::path& directory, std::string_view welcome, std::size_t sessionsToKeep)
    : impl_(std::make_unique<Impl>(directory, welcome, sessionsToKeep))
{}

JuceLogFile::~JuceLogFile() = default;

void JuceLogFile::write(std::string_view line)
{
    impl_->logger.logMessage(::juce::String::fromUTF8(line.data(), static_cast<int>(line.size())));
}

std::filesystem::path JuceLogFile::file() const
{
    return toPath(impl_->logger.getLogFile());
}

} // namespace gc::adapters
