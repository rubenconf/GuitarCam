// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/base/Error.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <string_view>

namespace {

gc::Expected<int> parsePositive(int value)
{
    if (value <= 0) {
        return std::unexpected(gc::Error{
            .code = gc::ErrorCode::InvalidArgument, .message = "value must be positive", .context = "parsePositive"});
    }
    return value;
}

gc::Expected<void> requireReady(bool ready)
{
    if (!ready) {
        return std::unexpected(
            gc::Error{.code = gc::ErrorCode::FailedPrecondition, .message = "not ready", .context = "requireReady"});
    }
    return {};
}

} // namespace

TEST_CASE("Expected holds the value when the operation succeeds", "[base][error]")
{
    const auto result = parsePositive(42);

    REQUIRE(result.has_value());
    CHECK(*result == 42);
}

TEST_CASE("Expected holds the error code, message and context when the operation fails", "[base][error]")
{
    const auto result = parsePositive(-1);

    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().code == gc::ErrorCode::InvalidArgument);
    CHECK(result.error().message == "value must be positive");
    CHECK(result.error().context == "parsePositive");
}

TEST_CASE("Expected<void> reports success and failure without a value", "[base][error]")
{
    CHECK(requireReady(true).has_value());

    const auto failure = requireReady(false);
    REQUIRE_FALSE(failure.has_value());
    CHECK(failure.error().code == gc::ErrorCode::FailedPrecondition);
}

TEST_CASE("A default error is Unknown with empty texts", "[base][error]")
{
    const gc::Error error;

    CHECK(error.code == gc::ErrorCode::Unknown);
    CHECK(error.message.empty());
    CHECK(error.context.empty());
}

TEST_CASE("Every error code has its canonical name", "[base][error]")
{
    const auto [code, name] = GENERATE(table<gc::ErrorCode, std::string_view>({
        {gc::ErrorCode::Cancelled, "Cancelled"},
        {gc::ErrorCode::Unknown, "Unknown"},
        {gc::ErrorCode::InvalidArgument, "InvalidArgument"},
        {gc::ErrorCode::DeadlineExceeded, "DeadlineExceeded"},
        {gc::ErrorCode::NotFound, "NotFound"},
        {gc::ErrorCode::AlreadyExists, "AlreadyExists"},
        {gc::ErrorCode::PermissionDenied, "PermissionDenied"},
        {gc::ErrorCode::ResourceExhausted, "ResourceExhausted"},
        {gc::ErrorCode::FailedPrecondition, "FailedPrecondition"},
        {gc::ErrorCode::Aborted, "Aborted"},
        {gc::ErrorCode::OutOfRange, "OutOfRange"},
        {gc::ErrorCode::Unimplemented, "Unimplemented"},
        {gc::ErrorCode::Internal, "Internal"},
        {gc::ErrorCode::Unavailable, "Unavailable"},
        {gc::ErrorCode::DataLoss, "DataLoss"},
    }));

    CAPTURE(name);
    CHECK(gc::toString(code) == name);
}
