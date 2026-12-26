// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/ports/TakeMetadataStore.h"

#include <map>

namespace gc::test {

/// Keeps take metadata in memory, by folder.
class FakeTakeMetadataStore final : public record::TakeMetadataStore {
public:
    Expected<void> save(const std::filesystem::path& folder, const record::TakeMetadata& metadata) override
    {
        takes[folder] = metadata;
        ++saves;
        return {};
    }

    Expected<record::TakeMetadata> load(const std::filesystem::path& folder) override
    {
        const auto found = takes.find(folder);
        if (found == takes.end()) {
            return std::unexpected(Error{.code = ErrorCode::NotFound, .message = "No take.json", .context = {}});
        }
        return found->second;
    }

    std::map<std::filesystem::path, record::TakeMetadata> takes;
    int saves{0};
};

} // namespace gc::test
