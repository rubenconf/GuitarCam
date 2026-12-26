// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/ports/TakeMetadataStore.h"

namespace gc::adapters {

/// `TakeMetadataStore` as `take.json` (JUCE `JSON`), replaced atomically through a temporary file. Reading is lenient:
/// a missing field keeps its default, so older files still load; a file that is not JSON or has no sample rate is
/// DataLoss.
class JuceTakeMetadataStore final : public record::TakeMetadataStore {
public:
    Expected<void> save(const std::filesystem::path& folder, const record::TakeMetadata& metadata) override;
    Expected<record::TakeMetadata> load(const std::filesystem::path& folder) override;
};

} // namespace gc::adapters
