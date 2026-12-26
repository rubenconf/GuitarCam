// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/CatalogDocument.h"

#include "core/session/LoadPolicy.h"

#include <string>
#include <utility>

namespace gc::application {

namespace {

constexpr std::string_view rootType = "GuitarCamPlugins";
constexpr std::string_view pluginType = "Plugin";
constexpr std::string_view failedType = "Failed";

session::Document node(std::string_view type)
{
    return session::Document{.type = std::string{type}, .attributes = {}, .children = {}};
}

std::string text(const session::Document& entry, std::string_view name)
{
    return std::string{entry.attribute(name).value_or("")};
}

} // namespace

session::Document toDocument(const plugins::PluginCatalog& catalog)
{
    session::Document root = node(rootType);
    root.setAttribute(session::schemaVersionAttribute, std::to_string(catalogSchemaVersion));
    for (const auto& plugin : catalog.plugins) {
        session::Document entry = node(pluginType);
        entry.setAttribute("id", plugin.id);
        entry.setAttribute("name", plugin.name);
        entry.setAttribute("vendor", plugin.vendor);
        entry.setAttribute("version", plugin.version);
        entry.setAttribute("format", plugin.format);
        entry.setAttribute("file", plugin.file);
        entry.setAttribute("instrument", plugin.instrument ? "true" : "false");
        entry.setAttribute("hostData", plugin.hostData);
        root.children.push_back(std::move(entry));
    }
    for (const auto& file : catalog.failedFiles) {
        session::Document entry = node(failedType);
        entry.setAttribute("file", file);
        root.children.push_back(std::move(entry));
    }
    return root;
}

Expected<plugins::PluginCatalog> catalogFromDocument(const session::Document& document)
{
    if (auto schema = session::checkSchema(document, rootType, catalogSchemaVersion); !schema) {
        return std::unexpected(std::move(schema.error()));
    }
    plugins::PluginCatalog catalog;
    for (const auto& entry : document.children) {
        if (entry.type == pluginType) {
            plugins::PluginDescription plugin{.id = text(entry, "id"),
                .name = text(entry, "name"),
                .vendor = text(entry, "vendor"),
                .version = text(entry, "version"),
                .format = text(entry, "format"),
                .file = text(entry, "file"),
                .instrument = entry.attribute("instrument") == "true",
                .hostData = text(entry, "hostData")};
            if (!plugin.id.empty() && !plugin.file.empty()) {
                catalog.plugins.push_back(std::move(plugin));
            }
        } else if (entry.type == failedType && !text(entry, "file").empty()) {
            catalog.failedFiles.push_back(text(entry, "file"));
        }
    }
    return catalog;
}

} // namespace gc::application
