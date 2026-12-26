// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/video/Camera.h"

#include <vector>

namespace gc::video {

/// Driven port: the cameras connected now and their exact modes. Main thread; may take ~100 ms.
class CameraCatalog {
public:
    CameraCatalog() = default;
    CameraCatalog(const CameraCatalog&) = delete;
    CameraCatalog& operator=(const CameraCatalog&) = delete;
    CameraCatalog(CameraCatalog&&) = delete;
    CameraCatalog& operator=(CameraCatalog&&) = delete;
    virtual ~CameraCatalog() = default;

    /// Every camera that can capture video, in the system's order. An empty list is not an error. Unavailable when the
    /// system's camera service cannot be asked at all.
    [[nodiscard]] virtual Expected<std::vector<CameraDevice>> list() = 0;
};

} // namespace gc::video
