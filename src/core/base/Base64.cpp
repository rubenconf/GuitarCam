// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/base/Base64.h"

#include <algorithm>
#include <cstdint>
#include <optional>

namespace gc {

namespace {

constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::optional<std::uint32_t> sextet(char c)
{
    const auto position = alphabet.find(c);
    if (position == std::string_view::npos) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(position);
}

} // namespace

std::string toBase64(std::span<const std::byte> data)
{
    std::string text;
    text.reserve((data.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < data.size(); i += 3) {
        const auto available = std::min<std::size_t>(3, data.size() - i);
        std::uint32_t group = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            group <<= 8U;
            if (k < available) {
                group |= std::to_integer<std::uint32_t>(data[i + k]);
            }
        }
        for (std::size_t k = 0; k < 4; ++k) {
            const auto index = (group >> (18U - 6U * k)) & 0x3FU;
            text.push_back(k <= available ? alphabet[index] : '=');
        }
    }
    return text;
}

Expected<std::vector<std::byte>> fromBase64(std::string_view text)
{
    const auto invalid = [&] {
        return std::unexpected(Error{.code = ErrorCode::InvalidArgument,
            .message = "Text is not valid base64",
            .context = std::string{text.substr(0, 32)}});
    };
    if (text.size() % 4 != 0) {
        return invalid();
    }
    std::vector<std::byte> data;
    data.reserve(text.size() / 4 * 3);
    for (std::size_t i = 0; i < text.size(); i += 4) {
        std::size_t padding = 0; // only the last group may end in '=' or "=="
        if (i + 4 == text.size()) {
            padding = static_cast<std::size_t>(text[i + 3] == '=') + static_cast<std::size_t>(text[i + 2] == '=');
        }
        std::uint32_t group = 0;
        for (std::size_t k = 0; k < 4; ++k) {
            group <<= 6U;
            if (k >= 4 - padding) {
                continue;
            }
            const auto value = sextet(text[i + k]);
            if (!value) {
                return invalid();
            }
            group |= *value;
        }
        for (std::size_t k = 0; k < 3 - padding; ++k) {
            data.push_back(static_cast<std::byte>((group >> (16U - 8U * k)) & 0xFFU));
        }
    }
    return data;
}

} // namespace gc
