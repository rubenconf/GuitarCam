// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/record/TakeMetadata.h"

#include <filesystem>

namespace gc::record {

/// Driven port: a take folder's `take.json`.
class TakeMetadataStore {
public:
    TakeMetadataStore() = default;
    TakeMetadataStore(const TakeMetadataStore&) = delete;
    TakeMetadataStore& operator=(const TakeMetadataStore&) = delete;
    TakeMetadataStore(TakeMetadataStore&&) = delete;
    TakeMetadataStore& operator=(TakeMetadataStore&&) = delete;
    virtual ~TakeMetadataStore() = default;

    /// Replaces the folder's `take.json` atomically.
    virtual Expected<void> save(const std::filesystem::path& folder, const TakeMetadata& metadata) = 0;
    /// NotFound when there is none, DataLoss when it cannot be read.
    virtual Expected<TakeMetadata> load(const std::filesystem::path& folder) = 0;
};

} // namespace gc::record
