// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/Camera.h"

#include <string>

namespace gc::adapters {

/// The value of FFmpeg's `framerate` option that makes its DirectShow input ask the camera for exactly `rate`.
std::string dshowFrameRate(const video::FrameRate& rate);

} // namespace gc::adapters
