// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/session/Settings.h"

#include "core/session/LoadPolicy.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <optional>
#include <string>
#include <utility>

namespace gc::session {

namespace {

constexpr std::string_view rootType = "GuitarCamSettings";
constexpr std::string_view audioDeviceType = "AudioDevice";
constexpr std::string_view stateAttribute = "state";
constexpr std::string_view hintAttribute = "directMonitorHintDismissed";
constexpr std::string_view cameraType = "Camera";
constexpr std::string_view recordingType = "Recording";
constexpr std::string_view cameraOffsetType = "CameraOffset";

std::string toText(double value)
{
    return std::format("{}", value); // shortest text that reads back as the same double
}

Document recordingDocument(const RecordingSetting& recording)
{
    Document node{.type = std::string{recordingType}, .attributes = {}, .children = {}};
    node.setAttribute("takesFolder", recording.takesFolder);
    node.setAttribute("countdownSeconds", std::to_string(recording.countdownSeconds));
    node.setAttribute("instrumentOffsetMs", toText(recording.instrumentOffsetMs));
    for (const auto& [id, milliseconds] : recording.cameraOffsetsMs) {
        Document offset{.type = std::string{cameraOffsetType}, .attributes = {}, .children = {}};
        offset.setAttribute("id", id);
        offset.setAttribute("ms", toText(milliseconds));
        node.children.push_back(std::move(offset));
    }
    return node;
}

/// from_chars also reads "nan" and "inf", which are no offsets.
std::optional<double> offsetFrom(const Document& node, std::string_view attribute)
{
    return parseNumber<double>(node.attribute(attribute)).and_then([](double value) {
        return std::isfinite(value) ? std::optional{value} : std::nullopt;
    });
}

/// Damaged values are dropped one by one: the rest of the recording settings stays.
RecordingSetting recordingFrom(const Document& node)
{
    RecordingSetting recording;
    recording.takesFolder = std::string{node.attribute("takesFolder").value_or("")};
    recording.countdownSeconds = std::max(parseNumber<int>(node.attribute("countdownSeconds")).value_or(0), 0);
    recording.instrumentOffsetMs = offsetFrom(node, "instrumentOffsetMs").value_or(0.0);
    for (const auto& offset : node.children) {
        const auto id = offset.attribute("id");
        const auto milliseconds = offsetFrom(offset, "ms");
        if (offset.type == cameraOffsetType && id && !id->empty() && milliseconds) {
            recording.cameraOffsetsMs.emplace_back(*id, *milliseconds);
        }
    }
    return recording;
}

Document cameraDocument(const CameraSetting& camera)
{
    Document node{.type = std::string{cameraType}, .attributes = {}, .children = {}};
    node.setAttribute("id", camera.id);
    node.setAttribute("name", camera.name);
    node.setAttribute("width", std::to_string(camera.width));
    node.setAttribute("height", std::to_string(camera.height));
    node.setAttribute("fpsNumerator", std::to_string(camera.fpsNumerator));
    node.setAttribute("fpsDenominator", std::to_string(camera.fpsDenominator));
    node.setAttribute("format", camera.format);
    return node;
}

/// The camera setting, or none when any value is missing or not a number (a damaged entry is dropped, not guessed).
std::optional<CameraSetting> cameraFrom(const Document& node)
{
    const auto id = node.attribute("id");
    const auto width = parseNumber<std::uint32_t>(node.attribute("width"));
    const auto height = parseNumber<std::uint32_t>(node.attribute("height"));
    const auto numerator = parseNumber<std::uint32_t>(node.attribute("fpsNumerator"));
    const auto denominator = parseNumber<std::uint32_t>(node.attribute("fpsDenominator"));
    const auto format = node.attribute("format");
    if (!id || id->empty() || !width || !height || !numerator || !denominator || !format) {
        return std::nullopt;
    }
    return CameraSetting{.id = std::string{*id},
        .name = std::string{node.attribute("name").value_or("")},
        .width = *width,
        .height = *height,
        .fpsNumerator = *numerator,
        .fpsDenominator = *denominator,
        .format = std::string{*format}};
}

} // namespace

Document toDocument(const Settings& settings)
{
    Document root{.type = std::string{rootType}, .attributes = {}, .children = {}};
    root.setAttribute(schemaVersionAttribute, std::to_string(Settings::schemaVersion));
    root.setAttribute(hintAttribute, settings.directMonitorHintDismissed ? "true" : "false");
    Document device{.type = std::string{audioDeviceType}, .attributes = {}, .children = {}};
    device.setAttribute(stateAttribute, settings.audioDeviceState);
    root.children.push_back(std::move(device));
    if (settings.camera) {
        root.children.push_back(cameraDocument(*settings.camera));
    }
    root.children.push_back(recordingDocument(settings.recording));
    return root;
}

Expected<Settings> settingsFromDocument(const Document& document)
{
    // Older versions lack only what was added after them.
    const int version = parseNumber<int>(document.attribute(schemaVersionAttribute)).value_or(0);
    const bool older = version >= 1 && version < Settings::schemaVersion;
    if (auto schema = checkSchema(document, rootType, older ? version : Settings::schemaVersion); !schema) {
        return std::unexpected(std::move(schema.error()));
    }
    Settings settings;
    settings.directMonitorHintDismissed = document.attribute(hintAttribute) == "true";
    if (const Document* device = document.child(audioDeviceType)) {
        settings.audioDeviceState = std::string{device->attribute(stateAttribute).value_or("")};
    }
    if (const Document* camera = document.child(cameraType)) {
        settings.camera = cameraFrom(*camera);
    }
    if (const Document* recording = document.child(recordingType)) {
        settings.recording = recordingFrom(*recording);
    }
    return settings;
}

double RecordingSetting::cameraOffsetMs(std::string_view cameraId) const
{
    const auto found = std::ranges::find(cameraOffsetsMs, cameraId, &std::pair<std::string, double>::first);
    return found == cameraOffsetsMs.end() ? 0.0 : found->second;
}

void RecordingSetting::setCameraOffsetMs(std::string_view cameraId, double milliseconds)
{
    const auto found = std::ranges::find(cameraOffsetsMs, cameraId, &std::pair<std::string, double>::first);
    if (found == cameraOffsetsMs.end()) {
        cameraOffsetsMs.emplace_back(cameraId, milliseconds);
    } else {
        found->second = milliseconds;
    }
}

} // namespace gc::session
