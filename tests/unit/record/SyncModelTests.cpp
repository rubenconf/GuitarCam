// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/SyncModel.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using gc::record::Latencies;
using gc::record::StreamDelays;
using gc::record::SyncOffsets;

TEST_CASE("Each stream's delay follows the sync table", "[record][sync]")
{
    struct Row {
        const char* name;
        Latencies latencies;
        SyncOffsets offsets;
        StreamDelays expected;
    };
    // Lout, Lin, Pi in samples at 48 kHz; offsets in ms (1 ms = 48 samples).
    const auto row = GENERATE(values<Row>({
        {"nothing", {}, {}, {.backing = 0, .instrument = 0, .instrumentDry = 0, .video = 0}},
        {"device latencies only", {.output = 240, .input = 192, .chain = 0}, {},
            {.backing = 0, .instrument = 432, .instrumentDry = 432, .video = 240}},
        {"chain latency delays only the processed stem", {.output = 240, .input = 192, .chain = 64}, {},
            {.backing = 0, .instrument = 496, .instrumentDry = 432, .video = 240}},
        {"instrument offset moves both stems", {.output = 240, .input = 192, .chain = 64}, {.instrumentMs = 2.0},
            {.backing = 0, .instrument = 592, .instrumentDry = 528, .video = 240}},
        {"negative instrument offset", {.output = 240, .input = 192, .chain = 0}, {.instrumentMs = -1.0},
            {.backing = 0, .instrument = 384, .instrumentDry = 384, .video = 240}},
        {"camera offset moves only the video", {.output = 240, .input = 192, .chain = 0}, {.cameraMs = 80.0},
            {.backing = 0, .instrument = 432, .instrumentDry = 432, .video = 4'080}},
        {"negative camera offset", {.output = 240, .input = 0, .chain = 0}, {.cameraMs = -10.0},
            {.backing = 0, .instrument = 240, .instrumentDry = 240, .video = -240}},
    }));
    CAPTURE(row.name);
    CHECK(gc::record::streamDelays(row.latencies, row.offsets, 48'000.0) == row.expected);
}

TEST_CASE("Offsets round to the nearest sample", "[record][sync]")
{
    CHECK(gc::record::toSamples(1.0, 44'100.0) == 44); // 44.1
    CHECK(gc::record::toSamples(1.5, 44'100.0) == 66); // 66.15
    CHECK(gc::record::toSamples(-1.5, 44'100.0) == -66);
    CHECK(gc::record::toSamples(0.01, 48'000.0) == 0);
}
