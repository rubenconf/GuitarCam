// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/session/Document.h"
#include "core/session/ports/DocumentStore.h"

#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace gc::session {

/// What loading a stored document gave: its value, or defaults and why.
template <typename T>
struct Loaded {
    T value{};
    /// Set when a stored document existed but could not be used; `value` then holds the defaults.
    std::optional<Error> problem;
    /// Where the unusable document was moved (empty when it was missing, or when moving it failed too).
    std::string backupName;
};

/// Loads document `name` and converts it with `fromDocument` (Expected<T>(const Document&)).
/// Missing → defaults, no problem. Unreadable, or rejected by `fromDocument` (e.g. another schema version) →
/// the file is moved aside, defaults are used and the problem is reported so the user can be told.
template <typename T, typename FromDocument>
[[nodiscard]] Loaded<T> loadOrDefaults(DocumentStore& store, std::string_view name, FromDocument fromDocument)
{
    auto document = store.load(name);
    if (!document && document.error().code == ErrorCode::NotFound) {
        return {};
    }
    auto value = document ? fromDocument(*document) : Expected<T>{std::unexpected(document.error())};
    if (value) {
        return Loaded<T>{.value = std::move(*value), .problem = std::nullopt, .backupName = {}};
    }
    auto backup = store.moveAside(name);
    return Loaded<T>{.value = T{}, .problem = std::move(value.error()), .backupName = backup ? std::move(*backup) : ""};
}

/// The root attribute that versions every stored document.
inline constexpr std::string_view schemaVersionAttribute = "schemaVersion";

/// Checks that `document` is of `type` and carries schema version `version` exactly (there are no migrations).
[[nodiscard]] Expected<void> checkSchema(const Document& document, std::string_view type, int version);

} // namespace gc::session
