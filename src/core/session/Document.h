// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <charconv>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gc::session {

/// A stored document (settings, session) independent of its file format: a type name, ordered string
/// attributes and child documents. Types and attribute names are XML-style names chosen by GuitarCam
/// (letters, digits, '_', '-', starting with a letter); values are any UTF-8 text.
struct Document {
    std::string type;
    std::vector<std::pair<std::string, std::string>> attributes;
    std::vector<Document> children;

    /// The value of `name`, or nullopt when the document does not have it.
    [[nodiscard]] std::optional<std::string_view> attribute(std::string_view name) const;
    /// Sets `name` to `value`, replacing an existing value in place or appending a new attribute.
    void setAttribute(std::string_view name, std::string value);
    /// The first child of type `childType`, or nullptr.
    [[nodiscard]] const Document* child(std::string_view childType) const;

    bool operator==(const Document&) const = default;
};

/// The number written in an attribute value; nullopt when absent or not exactly a number of this type.
template <typename Number>
[[nodiscard]] std::optional<Number> parseNumber(std::optional<std::string_view> text)
{
    if (!text) {
        return std::nullopt;
    }
    Number value{};
    const auto* end = text->data() + text->size(); // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    // from_chars takes a [first, last) range: no terminator is needed.
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
    const auto [last, error] = std::from_chars(text->data(), end, value);
    return error == std::errc{} && last == end ? std::optional{value} : std::nullopt;
}

} // namespace gc::session
