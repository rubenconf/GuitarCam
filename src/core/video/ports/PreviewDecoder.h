// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/video/Camera.h"
#include "core/video/PreviewFrame.h"
#include "core/video/ports/CameraStream.h"

#include <cstdint>

namespace gc::video {

/// Driven port: turns camera packets into preview images. Preview thread only.
class PreviewDecoder {
public:
    PreviewDecoder() = default;
    PreviewDecoder(const PreviewDecoder&) = delete;
    PreviewDecoder& operator=(const PreviewDecoder&) = delete;
    PreviewDecoder(PreviewDecoder&&) = delete;
    PreviewDecoder& operator=(PreviewDecoder&&) = delete;
    virtual ~PreviewDecoder() = default;

    /// Prepares for packets of `mode`. Unimplemented for a pixel format the preview cannot show.
    virtual Expected<void> configure(const CameraMode& mode) = 0;
    /// Decodes `packet` into `frame`, scaled down (never up) to fit `maxWidth` × `maxHeight` with its aspect ratio
    /// kept. DataLoss for a damaged frame (the next one may be fine).
    virtual Expected<void> decode(
        const CameraPacket& packet, std::uint32_t maxWidth, std::uint32_t maxHeight, PreviewFrame& frame) = 0;
};

} // namespace gc::video
