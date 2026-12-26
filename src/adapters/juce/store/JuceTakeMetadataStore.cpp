// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/store/JuceTakeMetadataStore.h"

#include "core/record/TakeFolder.h"

#include <juce_core/juce_core.h>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gc::adapters {

namespace {

constexpr int schemaVersion = 1;

using record::TakeState;
using record::VideoCoding;

constexpr std::array<std::pair<TakeState, std::string_view>, 4> stateNames{{
    {TakeState::Recording, "recording"},
    {TakeState::Recorded, "recorded"},
    {TakeState::Finalized, "finalized"},
    {TakeState::Failed, "failed"},
}};

constexpr std::array<std::pair<VideoCoding, std::string_view>, 4> codingNames{{
    {VideoCoding::Mjpeg, "mjpeg"},
    {VideoCoding::Yuyv422, "yuyv422"},
    {VideoCoding::Nv12, "nv12"},
    {VideoCoding::H264, "h264"},
}};

template <typename Enum, std::size_t Size>
juce::String nameOf(const std::array<std::pair<Enum, std::string_view>, Size>& names, Enum value)
{
    for (const auto& [item, name] : names) {
        if (item == value) {
            return juce::String{name.data(), name.size()};
        }
    }
    return {};
}

template <typename Enum, std::size_t Size>
Enum valueOf(const std::array<std::pair<Enum, std::string_view>, Size>& names, const juce::var& text, Enum fallback)
{
    for (const auto& [item, name] : names) {
        if (text.toString() == juce::String{name.data(), name.size()}) {
            return item;
        }
    }
    return fallback;
}

juce::String text(const std::string& value)
{
    return juce::String::fromUTF8(value.data(), static_cast<int>(value.size()));
}

std::string text(const juce::var& value)
{
    return value.toString().toStdString();
}

juce::var names(const std::vector<std::string>& values)
{
    juce::Array<juce::var> list;
    for (const auto& value : values) {
        list.add(text(value));
    }
    return list;
}

std::vector<std::string> names(const juce::var& list)
{
    std::vector<std::string> values;
    if (const auto* items = list.getArray(); items != nullptr) {
        for (const auto& item : *items) {
            values.push_back(text(item));
        }
    }
    return values;
}

juce::var count(std::uint64_t value)
{
    return static_cast<juce::int64>(value);
}

std::uint64_t count(const juce::var& value)
{
    const auto number = static_cast<juce::int64>(value);
    return number > 0 ? static_cast<std::uint64_t>(number) : 0;
}

juce::File fileIn(const std::filesystem::path& folder)
{
    const auto path = (folder / record::take_files::metadata).u8string();
    return juce::File{juce::String{path.c_str()}};
}

juce::var toJson(const record::TakeMetadata& metadata)
{
    auto* root = new juce::DynamicObject; // NOLINT(cppcoreguidelines-owning-memory): owned by the var below
    const juce::var json{root};
    root->setProperty("schema", schemaVersion);
    root->setProperty("appVersion", text(metadata.appVersion));
    root->setProperty("startedAt", text(metadata.startedAt));
    root->setProperty("state", nameOf(stateNames, metadata.state));

    auto* audio = new juce::DynamicObject; // NOLINT(cppcoreguidelines-owning-memory)
    root->setProperty("audio", juce::var{audio});
    audio->setProperty("device", text(metadata.audioDevice));
    audio->setProperty("sampleRate", metadata.sampleRate);
    audio->setProperty("bufferFrames", static_cast<int>(metadata.bufferFrames));
    audio->setProperty("input", text(metadata.input));
    audio->setProperty("dryChannels", metadata.dryChannels);
    audio->setProperty("outputLatency", static_cast<juce::int64>(metadata.latencies.output));
    audio->setProperty("inputLatency", static_cast<juce::int64>(metadata.latencies.input));
    audio->setProperty("chainLatency", static_cast<juce::int64>(metadata.latencies.chain));
    audio->setProperty("instrumentOffsetMs", metadata.offsets.instrumentMs);
    audio->setProperty("cameraOffsetMs", metadata.offsets.cameraMs);
    audio->setProperty("frames", count(metadata.audioFrames));
    audio->setProperty("framesDropped", count(metadata.audioFramesDropped));

    root->setProperty("plugins", names(metadata.plugins));

    if (metadata.backing) {
        auto* backing = new juce::DynamicObject; // NOLINT(cppcoreguidelines-owning-memory)
        root->setProperty("backing", juce::var{backing});
        backing->setProperty("file", text(metadata.backing->file));
        backing->setProperty("startSeconds", metadata.backing->startSeconds);
        backing->setProperty("plugins", names(metadata.backing->plugins));
    }

    if (metadata.camera) {
        const auto& camera = *metadata.camera;
        auto* video = new juce::DynamicObject; // NOLINT(cppcoreguidelines-owning-memory)
        root->setProperty("camera", juce::var{video});
        video->setProperty("name", text(camera.name));
        video->setProperty("width", static_cast<int>(camera.format.width));
        video->setProperty("height", static_cast<int>(camera.format.height));
        video->setProperty("fpsNumerator", static_cast<int>(camera.format.fpsNumerator));
        video->setProperty("fpsDenominator", static_cast<int>(camera.format.fpsDenominator));
        video->setProperty("coding", nameOf(codingNames, camera.format.coding));
        if (camera.firstPosition) {
            video->setProperty("firstPosition", static_cast<juce::int64>(*camera.firstPosition));
        }
        video->setProperty("framesWritten", count(camera.framesWritten));
        video->setProperty("framesBeforeStart", count(camera.framesBeforeStart));
        video->setProperty("framesDropped", count(camera.framesDropped));
    }

    auto* finalize = new juce::DynamicObject; // NOLINT(cppcoreguidelines-owning-memory)
    root->setProperty("finalize", juce::var{finalize});
    finalize->setProperty("duplicatedFrames", count(metadata.duplicatedFrames));
    finalize->setProperty("droppedFrames", count(metadata.droppedFramesCfr));
    root->setProperty("problem", text(metadata.problem));
    return json;
}

record::TakeMetadata fromJson(const juce::var& json)
{
    record::TakeMetadata metadata;
    metadata.appVersion = text(json["appVersion"]);
    metadata.startedAt = text(json["startedAt"]);
    metadata.state = valueOf(stateNames, json["state"], TakeState::Recording);
    const juce::var& audio = json["audio"];
    metadata.audioDevice = text(audio["device"]);
    metadata.sampleRate = static_cast<double>(audio["sampleRate"]);
    metadata.bufferFrames = static_cast<std::uint32_t>(count(audio["bufferFrames"]));
    metadata.input = text(audio["input"]);
    metadata.dryChannels = static_cast<int>(audio.getProperty("dryChannels", 1));
    metadata.latencies = {.output = static_cast<juce::int64>(audio["outputLatency"]),
        .input = static_cast<juce::int64>(audio["inputLatency"]),
        .chain = static_cast<juce::int64>(audio["chainLatency"])};
    metadata.offsets = {.instrumentMs = static_cast<double>(audio["instrumentOffsetMs"]),
        .cameraMs = static_cast<double>(audio["cameraOffsetMs"])};
    metadata.audioFrames = count(audio["frames"]);
    metadata.audioFramesDropped = count(audio["framesDropped"]);
    metadata.plugins = names(json["plugins"]);
    if (const juce::var& backing = json["backing"]; backing.isObject()) {
        metadata.backing = record::TakeBacking{.file = text(backing["file"]),
            .startSeconds = static_cast<double>(backing["startSeconds"]),
            .plugins = names(backing["plugins"])};
    }
    if (const juce::var& video = json["camera"]; video.isObject()) {
        record::TakeCamera camera;
        camera.name = text(video["name"]);
        camera.format = {.width = static_cast<std::uint32_t>(count(video["width"])),
            .height = static_cast<std::uint32_t>(count(video["height"])),
            .fpsNumerator = static_cast<std::uint32_t>(count(video["fpsNumerator"])),
            .fpsDenominator = static_cast<std::uint32_t>(count(video["fpsDenominator"])),
            .coding = valueOf(codingNames, video["coding"], VideoCoding::Mjpeg)};
        if (video.hasProperty("firstPosition")) {
            camera.firstPosition = static_cast<juce::int64>(video["firstPosition"]);
        }
        camera.framesWritten = count(video["framesWritten"]);
        camera.framesBeforeStart = count(video["framesBeforeStart"]);
        camera.framesDropped = count(video["framesDropped"]);
        metadata.camera = std::move(camera);
    }
    metadata.duplicatedFrames = count(json["finalize"]["duplicatedFrames"]);
    metadata.droppedFramesCfr = count(json["finalize"]["droppedFrames"]);
    metadata.problem = text(json["problem"]);
    return metadata;
}

} // namespace

Expected<void> JuceTakeMetadataStore::save(const std::filesystem::path& folder, const record::TakeMetadata& metadata)
{
    const auto file = fileIn(folder);
    if (!file.replaceWithText(juce::JSON::toString(toJson(metadata)))) {
        return std::unexpected(Error{.code = ErrorCode::Unavailable,
            .message = "Cannot write take.json",
            .context = file.getFullPathName().toStdString()});
    }
    return {};
}

Expected<record::TakeMetadata> JuceTakeMetadataStore::load(const std::filesystem::path& folder)
{
    const auto file = fileIn(folder);
    if (!file.existsAsFile()) {
        return std::unexpected(Error{
            .code = ErrorCode::NotFound, .message = "No take.json", .context = file.getFullPathName().toStdString()});
    }
    juce::var json;
    if (const auto parsed = juce::JSON::parse(file.loadFileAsString(), json); parsed.failed() || !json.isObject()) {
        return std::unexpected(Error{.code = ErrorCode::DataLoss,
            .message = "take.json cannot be read: " + parsed.getErrorMessage().toStdString(),
            .context = file.getFullPathName().toStdString()});
    }
    auto metadata = fromJson(json);
    if (metadata.sampleRate <= 0.0) {
        return std::unexpected(Error{.code = ErrorCode::DataLoss,
            .message = "take.json has no sample rate",
            .context = file.getFullPathName().toStdString()});
    }
    return metadata;
}

} // namespace gc::adapters
