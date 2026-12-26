// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/record/FinalizeJob.h"

#include "support/FakeMediaFinalizer.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <thread>

using gc::record::FinalizeJob;
using namespace std::chrono_literals;

namespace {

bool waitUntilDone(const FinalizeJob& job)
{
    const auto deadline = std::chrono::steady_clock::now() + 5s;
    while (!job.done() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(1ms);
    }
    return job.done();
}

} // namespace

TEST_CASE("A finalize job reports its progress and its outcome", "[record][finalize]")
{
    gc::test::FakeMediaFinalizer finalizer;
    FinalizeJob job{finalizer, {}, 8.0}; // 4 steps of 1 s: half of the take
    REQUIRE(waitUntilDone(job));
    const auto result = job.result();
    REQUIRE(result.has_value());
    REQUIRE(result->has_value());
    CHECK(result->value().duplicatedFrames == 3);
    CHECK(job.progress() == 1.0); // done is complete, whatever the estimate said
}

TEST_CASE("Progress never passes the end", "[record][finalize]")
{
    gc::test::FakeMediaFinalizer finalizer;
    finalizer.stepWait = 30ms;
    FinalizeJob job{finalizer, {}, 2.0};
    std::this_thread::sleep_for(100ms); // past 2 s of 4
    CHECK(job.progress() <= 1.0);
    REQUIRE(waitUntilDone(job));
}

TEST_CASE("A cancelled finalize job ends as Cancelled", "[record][finalize]")
{
    gc::test::FakeMediaFinalizer finalizer;
    finalizer.steps = 1'000;
    FinalizeJob job{finalizer, {}, 1'000.0};
    job.cancel();
    REQUIRE(waitUntilDone(job));
    REQUIRE(job.result().has_value());
    CHECK(job.result()->error().code == gc::ErrorCode::Cancelled);
    CHECK(job.progress() < 1.0);
}

TEST_CASE("A failed finalize job keeps the error", "[record][finalize]")
{
    gc::test::FakeMediaFinalizer finalizer;
    finalizer.failure = gc::Error{.code = gc::ErrorCode::Internal, .message = "exit 1", .context = "last lines"};
    FinalizeJob job{finalizer, {}, 4.0};
    REQUIRE(waitUntilDone(job));
    CHECK(job.result()->error().context == "last lines");
}

TEST_CASE("Destroying a running job cancels and waits for it", "[record][finalize]")
{
    gc::test::FakeMediaFinalizer finalizer;
    finalizer.steps = 100'000;
    {
        const FinalizeJob job{finalizer, {}, 1.0};
        std::this_thread::sleep_for(10ms);
    }
    CHECK(finalizer.runs == 1);
}
