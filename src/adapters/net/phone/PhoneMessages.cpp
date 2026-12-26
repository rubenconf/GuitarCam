// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/net/phone/PhoneMessages.h"

#include <cstddef>
#include <cstdint>
#include <format>
#include <ranges>
#include <span>

namespace gc::adapters {

namespace {

constexpr std::size_t timeBytes = 8;
constexpr std::size_t sizeBytes = 4;
constexpr std::size_t headerBytes = 16;
constexpr std::size_t keyAt = timeBytes + sizeBytes;

std::uint64_t littleEndian(std::span<const std::byte> bytes)
{
    std::uint64_t value = 0;
    for (const auto byte : bytes | std::views::reverse) {
        value = (value << 8U) | std::to_integer<std::uint64_t>(byte);
    }
    return value;
}

} // namespace

std::optional<std::vector<video::PhoneFrame>> parseFrames(std::string_view body)
{
    std::vector<video::PhoneFrame> frames;
    auto rest = std::as_bytes(std::span{body});
    while (!rest.empty()) {
        if (rest.size() < headerBytes) {
            return std::nullopt;
        }
        const auto header = rest.first(headerBytes);
        const auto size = static_cast<std::size_t>(littleEndian(header.subspan(timeBytes, sizeBytes)));
        rest = rest.subspan(headerBytes);
        if (size == 0 || size > rest.size()) {
            return std::nullopt;
        }
        const auto data = rest.first(size);
        frames.push_back({.capturedUs = static_cast<std::int64_t>(littleEndian(header.first(timeBytes))),
            .key = header.subspan(keyAt).front() != std::byte{0},
            .data = {data.begin(), data.end()}});
        rest = rest.subspan(size);
    }
    return frames;
}

std::string toJson(const video::PhoneOrder& order)
{
    return std::format(R"({{"revision":{},"take":{},"from":{},"until":{}}})", order.revision, order.take, order.fromUs,
        order.untilUs ? std::to_string(*order.untilUs) : "null");
}

} // namespace gc::adapters
