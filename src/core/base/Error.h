// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

namespace gc {

/// Kind of failure. Values and meanings follow the canonical status codes of gRPC and Abseil
/// (`absl::StatusCode`), so every module classifies failures the same way.
/// Not included: `Ok` (success is the value of an `Expected`) and `Unauthenticated` (no accounts).
enum class ErrorCode : std::uint8_t {
    Cancelled,          ///< The operation was cancelled, typically by the user.
    Unknown,            ///< An error that fits no other code; prefer a specific one.
    InvalidArgument,    ///< The input is invalid regardless of the system state.
    DeadlineExceeded,   ///< The operation did not finish in time.
    NotFound,           ///< A requested entity (file, device, plugin) does not exist.
    AlreadyExists,      ///< The entity to create already exists.
    PermissionDenied,   ///< The caller may not do this (e.g. camera blocked by OS privacy settings).
    ResourceExhausted,  ///< A resource ran out (disk space, queue capacity).
    FailedPrecondition, ///< The system is not in a state that allows the operation.
    Aborted,            ///< The operation was aborted by a concurrency conflict.
    OutOfRange,         ///< The operation went past a valid range.
    Unimplemented,      ///< The operation is not supported.
    Internal,           ///< An invariant broke: a bug.
    Unavailable,        ///< A device or service is temporarily unavailable; retrying may help.
    DataLoss,           ///< Unrecoverable data loss or corruption.
};

/// Canonical name of a code, e.g. "NotFound" (for logs and diagnostics, not for user-facing text).
[[nodiscard]] std::string_view toString(ErrorCode code) noexcept;

/// A failure: its kind, an English message for logs, and the context it happened in (a file path,
/// device or plugin name). Value type with no thread affinity. User-facing text is produced by the
/// UI from `code` and `context`; `message` is never shown to the user as is.
struct Error {
    ErrorCode code{ErrorCode::Unknown};
    std::string message;
    std::string context;
};

/// Result of a fallible operation: the value, or the `Error` that prevented it.
template <typename T>
using Expected = std::expected<T, Error>;

} // namespace gc
