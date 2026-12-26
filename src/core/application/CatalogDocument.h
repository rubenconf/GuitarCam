// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/plugins/PluginCatalog.h"
#include "core/session/Document.h"

#include <string_view>

namespace gc::application {

/// The plugin catalogue as a stored document ("plugins"): a cache of the last scan, so the browser
/// opens without scanning again.
inline constexpr std::string_view catalogDocumentName = "plugins";
inline constexpr int catalogSchemaVersion = 1;

[[nodiscard]] session::Document toDocument(const plugins::PluginCatalog& catalog);
/// InvalidArgument / FailedPrecondition from the schema check; entries without an id or file are dropped.
[[nodiscard]] Expected<plugins::PluginCatalog> catalogFromDocument(const session::Document& document);

} // namespace gc::application
