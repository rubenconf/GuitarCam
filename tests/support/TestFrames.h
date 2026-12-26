// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

// Camera frames of one colour for the FFmpeg adapter tests: raw YUYV and NV12 as a webcam sends them, and JPEGs made
// with FFmpeg's MJPEG encoder.

#include "core/video/ports/CameraStream.h"

// FFmpeg's headers are C without extern "C" guards.
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gc::test {

/// A YUYV frame of one colour (limited-range Y, Cb, Cr).
inline gc::video::CameraPacket yuyvFrame(
    std::uint32_t width, std::uint32_t height, std::uint8_t y, std::uint8_t cb, std::uint8_t cr)
{
    gc::video::CameraPacket packet;
    for (std::uint32_t i = 0; i < width * height / 2; ++i) {
        for (const auto value : {y, cb, y, cr}) {
            packet.data.push_back(static_cast<std::byte>(value));
        }
    }
    return packet;
}

// FFmpeg's C API hands out planes as raw pointers.
// NOLINTBEGIN(cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-type-reinterpret-cast)

/// A JPEG of one colour, made with FFmpeg's MJPEG encoder as a webcam would send it.
inline gc::video::CameraPacket jpegFrame(int width, int height, std::uint8_t y, std::uint8_t cb, std::uint8_t cr)
{
    const auto* encoder = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
    REQUIRE(encoder != nullptr);
    auto* context = avcodec_alloc_context3(encoder);
    context->width = width;
    context->height = height;
    context->pix_fmt = AV_PIX_FMT_YUVJ422P;
    context->time_base = {.num = 1, .den = 30};
    REQUIRE(avcodec_open2(context, encoder, nullptr) == 0);
    auto* frame = av_frame_alloc();
    frame->width = width;
    frame->height = height;
    frame->format = AV_PIX_FMT_YUVJ422P;
    REQUIRE(av_frame_get_buffer(frame, 0) == 0);
    for (int row = 0; row < height; ++row) {
        std::fill_n(frame->data[0] + (static_cast<std::ptrdiff_t>(row) * frame->linesize[0]), width, y);
        std::fill_n(frame->data[1] + (static_cast<std::ptrdiff_t>(row) * frame->linesize[1]), width / 2, cb);
        std::fill_n(frame->data[2] + (static_cast<std::ptrdiff_t>(row) * frame->linesize[2]), width / 2, cr);
    }
    REQUIRE(avcodec_send_frame(context, frame) == 0);
    auto* packet = av_packet_alloc();
    REQUIRE(avcodec_receive_packet(context, packet) == 0);
    gc::video::CameraPacket result;
    const auto* bytes = reinterpret_cast<const std::byte*>(packet->data);
    result.data.assign(bytes, bytes + packet->size);
    av_packet_free(&packet);
    av_frame_free(&frame);
    avcodec_free_context(&context);
    return result;
}

// NOLINTEND(cppcoreguidelines-pro-bounds-pointer-arithmetic,cppcoreguidelines-pro-type-reinterpret-cast)

/// An NV12 frame of one colour (limited-range Y, Cb, Cr): the Y plane, then Cb Cr pairs for each 2×2 block.
inline std::vector<std::byte> nv12Frame(
    std::uint32_t width, std::uint32_t height, std::uint8_t y, std::uint8_t cb, std::uint8_t cr)
{
    std::vector<std::byte> frame(static_cast<std::size_t>(width) * height, static_cast<std::byte>(y));
    for (std::uint32_t i = 0; i < width * height / 4; ++i) {
        frame.push_back(static_cast<std::byte>(cb));
        frame.push_back(static_cast<std::byte>(cr));
    }
    return frame;
}

} // namespace gc::test
