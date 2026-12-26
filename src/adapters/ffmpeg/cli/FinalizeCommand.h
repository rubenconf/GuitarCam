// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/record/FinalizePlan.h"

#include <string>
#include <vector>

namespace gc::adapters {

/// The ffmpeg command line that carries out a finalize plan: each stem shifted (silence
/// in front with `adelay`, or its start cut with `atrim`), the stems mixed without normalisation, the video converted
/// to constant frame rate and from full-range BT.601 (JPEG) to limited-range BT.709 with matching tags, H.264 CRF 18
/// `yuv420p`, AAC 320 kbps at 48 kHz, the shortest stream's length, `+faststart`. Progress goes to stdout
/// (`-progress pipe:1`), errors to stderr. Paths are UTF-8; `arguments[0]` is `ffmpeg`.
[[nodiscard]] std::vector<std::string> finalizeCommand(const record::FinalizePlan& plan, const std::string& ffmpeg);

} // namespace gc::adapters
