// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/session/Session.h"

#include "core/session/LoadPolicy.h"

#include <format>
#include <optional>
#include <string>

namespace gc::session {

namespace {

constexpr std::string_view rootType = "GuitarCamSession";
constexpr std::string_view trackType = "Track";
constexpr std::string_view backingType = "Backing";
constexpr std::string_view monitorType = "Monitor";
constexpr std::string_view pluginType = "Plugin";

Document node(std::string_view type)
{
    return Document{.type = std::string{type}, .attributes = {}, .children = {}};
}

Document trackDocument(std::string_view type, const Session::Track& value)
{
    Document track = node(type);
    track.setAttribute("input", value.input);
    track.setAttribute("gainDb", std::format("{}", value.gainDb));
    track.setAttribute("muted", value.muted ? "true" : "false");
    for (const auto& plugin : value.plugins) {
        Document entry = node(pluginType);
        entry.setAttribute("id", plugin.id);
        entry.setAttribute("name", plugin.name);
        entry.setAttribute("vendor", plugin.vendor);
        entry.setAttribute("version", plugin.version);
        entry.setAttribute("format", plugin.format);
        entry.setAttribute("file", plugin.file);
        entry.setAttribute("hostData", plugin.hostData);
        entry.setAttribute("bypassed", plugin.bypassed ? "true" : "false");
        entry.setAttribute("state", plugin.state);
        track.children.push_back(std::move(entry));
    }
    return track;
}

/// Values that do not parse keep their defaults; plugins without an id are skipped.
Session::Track trackFrom(const Document& document)
{
    Session::Track track;
    track.input = std::string{document.attribute("input").value_or(track.input)};
    track.gainDb = parseNumber<float>(document.attribute("gainDb")).value_or(track.gainDb);
    track.muted = document.attribute("muted") == "true";
    for (const auto& entry : document.children) {
        if (entry.type != pluginType || entry.attribute("id").value_or("").empty()) {
            continue;
        }
        const auto text = [&entry](std::string_view name) { return std::string{entry.attribute(name).value_or("")}; };
        track.plugins.push_back(Session::Plugin{.id = text("id"),
            .name = text("name"),
            .vendor = text("vendor"),
            .version = text("version"),
            .format = text("format"),
            .file = text("file"),
            .hostData = text("hostData"),
            .bypassed = entry.attribute("bypassed") == "true",
            .state = text("state")});
    }
    return track;
}

} // namespace

Document toDocument(const Session& session)
{
    Document root = node(rootType);
    root.setAttribute(schemaVersionAttribute, std::to_string(Session::schemaVersion));
    root.children.push_back(trackDocument(trackType, session.track));

    Document backing = trackDocument(backingType, session.backing.track);
    backing.setAttribute("file", session.backing.file);
    backing.setAttribute("playheadSeconds", std::format("{}", session.backing.playheadSeconds));
    root.children.push_back(std::move(backing));

    Document monitor = node(monitorType);
    monitor.setAttribute("gainDb", std::format("{}", session.monitor.gainDb));
    monitor.setAttribute("outputLeft", std::to_string(session.monitor.outputLeft));
    monitor.setAttribute("outputRight", std::to_string(session.monitor.outputRight));
    root.children.push_back(std::move(monitor));
    return root;
}

Expected<Session> sessionFromDocument(const Document& document)
{
    // Version 1 is version 2 without plugins.
    const bool version1 = document.type == rootType && document.attribute(schemaVersionAttribute) == "1";
    if (auto schema = checkSchema(document, rootType, version1 ? 1 : Session::schemaVersion); !schema) {
        return std::unexpected(std::move(schema.error()));
    }
    Session session;
    if (const Document* track = document.child(trackType)) {
        session.track = trackFrom(*track);
    }
    if (const Document* backing = document.child(backingType)) {
        session.backing.file = std::string{backing->attribute("file").value_or("")};
        session.backing.playheadSeconds =
            parseNumber<double>(backing->attribute("playheadSeconds")).value_or(session.backing.playheadSeconds);
        session.backing.track = trackFrom(*backing);
    }
    if (const Document* monitor = document.child(monitorType)) {
        session.monitor.gainDb = parseNumber<float>(monitor->attribute("gainDb")).value_or(session.monitor.gainDb);
        session.monitor.outputLeft =
            parseNumber<std::uint16_t>(monitor->attribute("outputLeft")).value_or(session.monitor.outputLeft);
        session.monitor.outputRight =
            parseNumber<std::uint16_t>(monitor->attribute("outputRight")).value_or(session.monitor.outputRight);
    }
    return session;
}

} // namespace gc::session
