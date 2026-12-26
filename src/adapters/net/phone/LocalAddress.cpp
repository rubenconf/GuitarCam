// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/net/phone/LocalAddress.h"

// The sockets of every system, started where they need it.
#include <httplib.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>

namespace gc::adapters {

namespace {

std::optional<std::array<std::uint8_t, 4>> parseAddress(std::string_view text)
{
    std::array<std::uint8_t, 4> parts{};
    const char* at = text.data();
    const char* const end = at + text.size(); // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic): from_chars
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) {
            if (at == end || *at != '.') {
                return std::nullopt;
            }
            ++at; // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
        }
        const auto [next, error] = std::from_chars(at, end, parts.at(i));
        if (error != std::errc{}) {
            return std::nullopt;
        }
        at = next;
    }
    return at == end ? std::optional{parts} : std::nullopt;
}

void closeSocket(socket_t socket)
{
#ifdef _WIN32
    closesocket(socket);
#else
    close(socket);
#endif
}

} // namespace

std::optional<std::string> localAddress()
{
    // Connecting a UDP socket only chooses the way out, and with it this PC's address. The destination is one reserved
    // for documentation.
    const socket_t socket = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (socket == INVALID_SOCKET) // NOLINT(modernize-use-integer-sign-comparison): the system's own constant
    {
        return std::nullopt;
    }
    sockaddr_in there{};
    there.sin_family = AF_INET;
    there.sin_port = htons(9);
    inet_pton(AF_INET, "192.0.2.1", &there.sin_addr);
    sockaddr_in here{};
    socklen_t size = sizeof(here);
    std::array<char, INET_ADDRSTRLEN> text{};
    // NOLINTBEGIN(cppcoreguidelines-pro-type-reinterpret-cast): the sockets' own way of passing addresses
    const bool found = connect(socket, reinterpret_cast<const sockaddr*>(&there), sizeof(there)) == 0 &&
        getsockname(socket, reinterpret_cast<sockaddr*>(&here), &size) == 0 &&
        inet_ntop(AF_INET, &here.sin_addr, text.data(), text.size()) != nullptr;
    // NOLINTEND(cppcoreguidelines-pro-type-reinterpret-cast)
    closeSocket(socket);
    std::string address{text.data()};
    if (!found || address.starts_with("127.") || address.starts_with("0.")) {
        return std::nullopt;
    }
    return address;
}

bool isPrivateAddress(std::string_view address)
{
    const auto parts = parseAddress(address);
    if (!parts) {
        return false;
    }
    const auto [a, b, c, d] = *parts;
    return a == 10 || a == 127 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) || (a == 169 && b == 254);
}

} // namespace gc::adapters
