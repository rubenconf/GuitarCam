// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/FinalizePlan.h"
#include "core/record/TakeMetadata.h"
#include "core/record/ports/TakeMetadataStore.h"

#include <filesystem>
#include <optional>
#include <vector>

namespace gc::record {

/// A take whose recording or finalize did not end (the app stopped while recording, or quit before finalize).
struct UnfinishedTake {
    std::filesystem::path folder;
    TakeMetadata metadata;
};

/// The take folders under `base` left in the Recording or Recorded state with their processed stem present, newest
/// first. Folders without a readable `take.json` are not takes and are skipped.
[[nodiscard]] std::vector<UnfinishedTake> findUnfinishedTakes(
    const std::filesystem::path& base, TakeMetadataStore& store);

/// What to finalize in `folder`: the processed stem, and the video when the take had a camera,
/// wrote a frame and the file is there. The stems' delays come from the recorded latencies and offsets.
[[nodiscard]] FinalizeRequest finalizeRequest(const std::filesystem::path& folder, const TakeMetadata& metadata);

} // namespace gc::record
