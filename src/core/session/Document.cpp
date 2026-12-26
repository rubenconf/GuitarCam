// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/session/Document.h"

#include <algorithm>

namespace gc::session {

std::optional<std::string_view> Document::attribute(std::string_view name) const
{
    const auto found = std::ranges::find(attributes, name, &std::pair<std::string, std::string>::first);
    if (found == attributes.end()) {
        return std::nullopt;
    }
    return found->second;
}

void Document::setAttribute(std::string_view name, std::string value)
{
    const auto found = std::ranges::find(attributes, name, &std::pair<std::string, std::string>::first);
    if (found == attributes.end()) {
        attributes.emplace_back(name, std::move(value));
    } else {
        found->second = std::move(value);
    }
}

const Document* Document::child(std::string_view childType) const
{
    const auto found = std::ranges::find(children, childType, &Document::type);
    return found == children.end() ? nullptr : &*found;
}

} // namespace gc::session
