// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/TakeRecovery.h"

#include "core/record/SyncModel.h"
#include "core/record/TakeFolder.h"

#include <algorithm>
#include <system_error>
#include <utility>

namespace gc::record {

std::vector<UnfinishedTake> findUnfinishedTakes(const std::filesystem::path& base, TakeMetadataStore& store)
{
    std::vector<UnfinishedTake> found;
    // Advanced by hand: the range-for form throws when the drive fails or goes away half way.
    std::error_code listing;
    std::filesystem::directory_iterator entries{base, listing};
    for (; !listing && entries != std::filesystem::directory_iterator{}; entries.increment(listing)) {
        const auto& entry = *entries;
        std::error_code error;
        if (!entry.is_directory(error) || !std::filesystem::exists(entry.path() / take_files::processedStem, error)) {
            continue;
        }
        auto metadata = store.load(entry.path());
        if (!metadata || (metadata->state != TakeState::Recording && metadata->state != TakeState::Recorded)) {
            continue;
        }
        found.push_back({.folder = entry.path(), .metadata = std::move(*metadata)});
    }
    // Folder names are start times, so the newest sorts last.
    std::ranges::sort(found, std::ranges::greater{}, [](const UnfinishedTake& take) { return take.folder.filename(); });
    return found;
}

FinalizeRequest finalizeRequest(const std::filesystem::path& folder, const TakeMetadata& metadata)
{
    const auto delays = streamDelays(metadata.latencies, metadata.offsets, metadata.sampleRate);
    FinalizeRequest request{.sampleRate = metadata.sampleRate,
        .video = std::nullopt,
        .mix = {{.file = folder / take_files::processedStem, .delay = delays.instrument}},
        .output = folder / take_files::output};
    if (metadata.backing) {
        request.mix.push_back({.file = folder / take_files::backingStem, .delay = delays.backing});
    }
    std::error_code error;
    if (!metadata.camera || !std::filesystem::exists(folder / take_files::video, error)) {
        return request;
    }
    const TakeCamera& camera = *metadata.camera;
    if (const std::optional<std::int64_t> first = camera.firstPosition; first.has_value()) {
        request.video = VideoInput{.file = folder / take_files::video,
            .delay = delays.video,
            .firstPosition = *first,
            .fpsNumerator = camera.format.fpsNumerator,
            .fpsDenominator = camera.format.fpsDenominator,
            .coding = camera.format.coding};
    }
    return request;
}

} // namespace gc::record
