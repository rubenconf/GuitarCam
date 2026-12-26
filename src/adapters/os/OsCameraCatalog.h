// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/ports/CameraCatalog.h"

namespace gc::adapters {

/// `CameraCatalog` over the operating system: V4L2 on Linux (`/dev/videoN`), DirectShow on Windows (ids are
/// the device names FFmpeg's dshow input accepts as `video=<id>`).
class OsCameraCatalog final : public video::CameraCatalog {
public:
    [[nodiscard]] Expected<std::vector<video::CameraDevice>> list() override;
};

} // namespace gc::adapters
