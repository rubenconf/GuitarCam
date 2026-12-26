// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/base/Base64.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <string_view>
#include <vector>

namespace {

std::vector<std::byte> bytes(std::string_view text)
{
    std::vector<std::byte> data;
    for (const char c : text) {
        data.push_back(static_cast<std::byte>(c));
    }
    return data;
}

} // namespace

TEST_CASE("Base64 encodes the RFC 4648 test vectors", "[base][base64]")
{
    CHECK(gc::toBase64(bytes("")).empty());
    CHECK(gc::toBase64(bytes("f")) == "Zg==");
    CHECK(gc::toBase64(bytes("fo")) == "Zm8=");
    CHECK(gc::toBase64(bytes("foo")) == "Zm9v");
    CHECK(gc::toBase64(bytes("foob")) == "Zm9vYg==");
    CHECK(gc::toBase64(bytes("fooba")) == "Zm9vYmE=");
    CHECK(gc::toBase64(bytes("foobar")) == "Zm9vYmFy");
}

TEST_CASE("Base64 decodes what it encodes, for every byte value", "[base][base64]")
{
    std::vector<std::byte> all;
    all.reserve(256);
    for (int value = 0; value < 256; ++value) {
        all.push_back(static_cast<std::byte>(value));
    }
    for (std::size_t length = 0; length <= all.size(); length += 37) {
        const std::vector<std::byte> data(all.begin(), all.begin() + static_cast<std::ptrdiff_t>(length));
        const auto decoded = gc::fromBase64(gc::toBase64(data));
        REQUIRE(decoded.has_value());
        CHECK(*decoded == data);
    }
    CHECK(gc::fromBase64("Zm9vYmE=").value() == bytes("fooba"));
}

TEST_CASE("Base64 refuses text that is not padded base64", "[base][base64]")
{
    for (const std::string_view bad : {"Zm9", "Zm9v!A==", "Zm 9v", "=Zm9", "Zg=a", "Z===", "Zm9v\n"}) {
        INFO(bad);
        const auto decoded = gc::fromBase64(bad);
        REQUIRE_FALSE(decoded.has_value());
        CHECK(decoded.error().code == gc::ErrorCode::InvalidArgument);
    }
}
