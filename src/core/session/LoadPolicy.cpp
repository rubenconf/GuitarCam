// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/session/LoadPolicy.h"

#include <format>

namespace gc::session {

Expected<void> checkSchema(const Document& document, std::string_view type, int version)
{
    if (document.type != type) {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
            .message = std::format("expected a {} document, found {}", type, document.type),
            .context = std::string{type}});
    }
    const auto stored = document.attribute(schemaVersionAttribute);
    if (stored != std::to_string(version)) {
        return std::unexpected(Error{.code = ErrorCode::FailedPrecondition,
            .message =
                std::format("schema version {} is not the supported version {}", stored.value_or("(none)"), version),
            .context = std::string{type}});
    }
    return {};
}

} // namespace gc::session
