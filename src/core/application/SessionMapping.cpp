// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/SessionMapping.h"

#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <ranges>
#include <vector>

namespace gc::application {

namespace {

std::optional<std::uint16_t> channel(std::string_view text)
{
    std::uint16_t value = 0;
    const auto* end = text.data() + text.size(); // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    // from_chars takes a [first, last) range: no terminator is needed.
    // NOLINTNEXTLINE(bugprone-suspicious-stringview-data-usage)
    const auto [last, error] = std::from_chars(text.data(), end, value);
    return error == std::errc{} && last == end ? std::optional{value} : std::nullopt;
}

} // namespace

std::string toText(const audio::InputSource& source)
{
    switch (source.kind) {
    case audio::InputSource::Kind::Mono: return std::format("mono {}", source.left);
    case audio::InputSource::Kind::Stereo: return std::format("stereo {} {}", source.left, source.right);
    case audio::InputSource::Kind::None: break;
    }
    return "none";
}

audio::InputSource inputFromText(std::string_view text)
{
    std::vector<std::string_view> words;
    for (const auto word : std::views::split(text, ' ')) {
        if (!word.empty()) {
            words.emplace_back(word.begin(), word.end());
        }
    }
    if (words.size() == 2 && words[0] == "mono") {
        if (const auto left = channel(words[1])) {
            return audio::InputSource::mono(*left);
        }
    }
    if (words.size() == 3 && words[0] == "stereo") {
        const auto left = channel(words[1]);
        const auto right = channel(words[2]);
        if (left && right) {
            return audio::InputSource::stereo(*left, *right);
        }
    }
    return audio::InputSource::none();
}

std::string toText(const std::filesystem::path& path)
{
    const auto utf8 = path.u8string();
    return {utf8.begin(), utf8.end()};
}

std::filesystem::path pathFromText(std::string_view text)
{
    return {std::u8string{text.begin(), text.end()}};
}

} // namespace gc::application
