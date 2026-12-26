// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/session/ports/DocumentStore.h"

#include <algorithm>
#include <format>
#include <map>
#include <string>
#include <string_view>
#include <utility>

namespace gc::test {

/// In-memory `DocumentStore` that honours the port contract. `corrupt` simulates an unreadable stored file.
class FakeDocumentStore final : public session::DocumentStore {
public:
    Expected<session::Document> load(std::string_view name) override
    {
        const auto found = entries_.find(std::string{name});
        if (found == entries_.end()) {
            return std::unexpected(Error{.code = ErrorCode::NotFound, .message = "no stored document", .context = {}});
        }
        if (!found->second.readable) {
            return std::unexpected(Error{.code = ErrorCode::DataLoss, .message = "unreadable", .context = {}});
        }
        return found->second.document;
    }

    Expected<void> save(std::string_view name, const session::Document& document) override
    {
        if (!hasValidNames(document)) {
            return std::unexpected(Error{.code = ErrorCode::InvalidArgument, .message = "invalid name", .context = {}});
        }
        entries_[std::string{name}] = Entry{.document = document, .readable = true};
        return {};
    }

    Expected<std::string> moveAside(std::string_view name) override
    {
        const auto found = entries_.find(std::string{name});
        if (found == entries_.end()) {
            return std::unexpected(Error{.code = ErrorCode::NotFound, .message = "no stored document", .context = {}});
        }
        auto backupName = std::format("{}.bak-{}", name, ++backups_);
        backupEntries_[backupName] = std::move(found->second);
        entries_.erase(found);
        return backupName;
    }

    void corrupt(std::string_view name) { entries_[std::string{name}] = Entry{.document = {}, .readable = false}; }
    [[nodiscard]] bool hasBackup(std::string_view backupName) const
    {
        return backupEntries_.contains(std::string{backupName});
    }

private:
    struct Entry {
        session::Document document;
        bool readable{true};
    };

    // The same rule as XML names, restricted to ASCII (GuitarCam's names are ASCII).
    static bool isValidName(std::string_view name)
    {
        const auto letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
        const auto body = [&](char c) { return letter(c) || (c >= '0' && c <= '9') || c == '-' || c == '.'; };
        return !name.empty() && letter(name.front()) && std::ranges::all_of(name.substr(1), body);
    }

    static bool hasValidNames(const session::Document& document)
    {
        return isValidName(document.type) &&
            std::ranges::all_of(document.attributes, [](const auto& a) { return isValidName(a.first); }) &&
            std::ranges::all_of(document.children, hasValidNames);
    }

    std::map<std::string, Entry, std::less<>> entries_;
    std::map<std::string, Entry, std::less<>> backupEntries_;
    int backups_{0};
};

} // namespace gc::test
