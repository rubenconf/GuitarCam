// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/session/Document.h"

#include <string>
#include <string_view>

namespace gc::session {

/// Driven port: keeps named documents (e.g. "settings", "session") in the app data folder.
/// Called from the main thread only.
class DocumentStore {
public:
    DocumentStore() = default;
    DocumentStore(const DocumentStore&) = delete;
    DocumentStore& operator=(const DocumentStore&) = delete;
    DocumentStore(DocumentStore&&) = delete;
    DocumentStore& operator=(DocumentStore&&) = delete;
    virtual ~DocumentStore() = default;

    /// The stored document. Fails with NotFound when there is none and with DataLoss when it cannot be read or parsed.
    virtual Expected<Document> load(std::string_view name) = 0;

    /// Replaces the stored document atomically: after a failure the previous document is still there, whole.
    /// Fails with InvalidArgument when a type or attribute name is not a valid name (see `Document`).
    virtual Expected<void> save(std::string_view name, const Document& document) = 0;

    /// Moves the stored document out of the way, keeping it as a backup the user can find, and returns the
    /// backup's file name (for the message to the user). Afterwards `load(name)` fails with NotFound.
    virtual Expected<std::string> moveAside(std::string_view name) = 0;
};

} // namespace gc::session
