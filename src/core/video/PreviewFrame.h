// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>
#include <vector>

namespace gc::video {

/// A decoded camera frame for the preview: 4 bytes per pixel in B, G, R, A order (alpha 255), rows without padding.
struct PreviewFrame {
    std::uint32_t width{0};
    std::uint32_t height{0};
    std::vector<std::uint8_t> pixels;
    std::uint64_t number{0}; ///< the capture's frame number
};

} // namespace gc::video
