// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/ffmpeg/cli/FfmpegProgress.h"

#include <catch2/catch_test_macros.hpp>

using gc::adapters::FfmpegProgress;

TEST_CASE("ffmpeg's progress lines give the output time, the frame counts and the end", "[ffmpeg][progress]")
{
    FfmpegProgress progress;
    CHECK_FALSE(progress.read("frame=0"));
    CHECK_FALSE(progress.read("out_time_us=N/A")); // before ffmpeg knows
    CHECK(progress.read("out_time_us=1500000"));
    CHECK(progress.seconds() == 1.5);
    CHECK_FALSE(progress.read("out_time_us=1500000")); // no news
    CHECK_FALSE(progress.read("out_time_us=-9"));
    CHECK(progress.read("out_time_us=2000000"));
    CHECK_FALSE(progress.read("dup_frames=68"));
    CHECK_FALSE(progress.read("drop_frames=2"));
    CHECK_FALSE(progress.read("out_time=00:00:02.000000")); // another key with the same prefix
    CHECK_FALSE(progress.ended());
    CHECK_FALSE(progress.read("progress=continue"));
    CHECK_FALSE(progress.ended());
    progress.read("progress=end");

    CHECK(progress.seconds() == 2.0);
    CHECK(progress.duplicatedFrames() == 68);
    CHECK(progress.droppedFrames() == 2);
    CHECK(progress.ended());
}

TEST_CASE("Damaged progress lines change nothing", "[ffmpeg][progress]")
{
    FfmpegProgress progress;
    progress.read("dup_frames=12");
    progress.read("dup_frames=12x");
    progress.read("dup_frames=");
    progress.read("dup_frames");
    CHECK(progress.duplicatedFrames() == 12);
}
