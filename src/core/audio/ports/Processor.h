// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstddef>
#include <span>

namespace gc::audio {

/// Driven port: one audio effect in a track chain — a hosted plugin or a test processor.
/// `prepare` and `release` run on the main thread while the processor is not in a published chain; they may allocate.
/// `process` runs on the audio thread and must be real-time safe. It works in place on
/// `channels()` buffers (1 or 2, fixed by the adapter when the processor was created) of `frames` samples,
/// `frames` ≤ the `maxFrames` given to `prepare`.
class Processor {
public:
    Processor() = default;
    Processor(const Processor&) = delete;
    Processor& operator=(const Processor&) = delete;
    Processor(Processor&&) = delete;
    Processor& operator=(Processor&&) = delete;
    virtual ~Processor() = default;

    [[nodiscard]] virtual std::size_t channels() const noexcept = 0;
    virtual void prepare(double sampleRate, std::size_t maxFrames) = 0;
    virtual void process(std::span<float* const> channels, std::size_t frames) noexcept = 0;
    virtual void release() = 0;
};

} // namespace gc::audio
