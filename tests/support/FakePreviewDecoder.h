// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/ports/PreviewDecoder.h"

#include <atomic>
#include <optional>

namespace gc::test {

/// A `PreviewDecoder` that "decodes" a packet into a 1-pixel-per-byte grey image of the requested size limit, or fails
/// for packets whose first byte is 0xDD. Counts its calls (thread-safe reads).
class FakePreviewDecoder final : public video::PreviewDecoder {
public:
    static constexpr std::byte damagedMarker{0xDD};

    Expected<void> configure(const video::CameraMode& mode) override
    {
        configured_ = mode;
        if (mode.format == video::PixelFormat::H264 || mode.format == video::PixelFormat::Other) {
            return std::unexpected(
                Error{.code = ErrorCode::Unimplemented, .message = "no", .context = mode.formatName});
        }
        return {};
    }

    Expected<void> decode(const video::CameraPacket& packet, std::uint32_t maxWidth, std::uint32_t maxHeight,
        video::PreviewFrame& frame) override
    {
        decodes_.fetch_add(1);
        lastMaxWidth_.store(maxWidth);
        lastMaxHeight_.store(maxHeight);
        if (!packet.data.empty() && packet.data.front() == damagedMarker) {
            return std::unexpected(Error{.code = ErrorCode::DataLoss, .message = "damaged", .context = {}});
        }
        frame.width = 4;
        frame.height = 2;
        frame.pixels.assign(std::size_t{4} * 2 * 4, 0x80);
        return {};
    }

    [[nodiscard]] int decodes() const noexcept { return decodes_.load(); }
    [[nodiscard]] std::uint32_t lastMaxWidth() const noexcept { return lastMaxWidth_.load(); }
    [[nodiscard]] std::uint32_t lastMaxHeight() const noexcept { return lastMaxHeight_.load(); }
    [[nodiscard]] const std::optional<video::CameraMode>& configured() const noexcept { return configured_; }

private:
    std::optional<video::CameraMode> configured_;
    std::atomic<int> decodes_{0};
    std::atomic<std::uint32_t> lastMaxWidth_{0};
    std::atomic<std::uint32_t> lastMaxHeight_{0};
};

} // namespace gc::test
