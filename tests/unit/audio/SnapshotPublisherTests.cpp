// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/SnapshotPublisher.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>

using gc::audio::SnapshotPublisher;

namespace {

/// Counts live instances, to see exactly when the publisher deletes a snapshot.
struct Counted {
    explicit Counted(int v, std::atomic<int>& live)
        : value{v}
        , alive{live}
    {
        alive.fetch_add(1);
    }
    Counted(const Counted&) = delete;
    Counted& operator=(const Counted&) = delete;
    Counted(Counted&&) = delete;
    Counted& operator=(Counted&&) = delete;
    ~Counted() { alive.fetch_sub(1); }

    int value;
    std::atomic<int>& alive;
};

} // namespace

TEST_CASE("The audio side sees nothing until a snapshot is published", "[audio][snapshot]")
{
    const SnapshotPublisher<int> publisher;

    CHECK(publisher.acquire() == nullptr);
}

TEST_CASE("A published snapshot is what the next block acquires", "[audio][snapshot]")
{
    SnapshotPublisher<int> publisher;

    publisher.publish(std::make_unique<const int>(7));

    REQUIRE(publisher.acquire() != nullptr);
    CHECK(*publisher.acquire() == 7);
}

TEST_CASE("A replaced snapshot lives until a block has finished after the swap", "[audio][snapshot]")
{
    std::atomic<int> live{0};
    SnapshotPublisher<Counted> publisher;
    publisher.publish(std::make_unique<const Counted>(1, live));
    const Counted* inUse = publisher.acquire(); // a block starts with snapshot 1

    publisher.publish(std::make_unique<const Counted>(2, live));
    CHECK(publisher.collect() == 1);
    CHECK(live == 2);
    CHECK(inUse->value == 1); // still valid for the running block

    publisher.blockDone(); // that block ends
    CHECK(publisher.collect() == 0);
    CHECK(live == 1);
    CHECK(publisher.acquire()->value == 2);
}

TEST_CASE("Publishing nothing retires the current snapshot", "[audio][snapshot]")
{
    std::atomic<int> live{0};
    SnapshotPublisher<Counted> publisher;
    publisher.publish(std::make_unique<const Counted>(1, live));

    publisher.publish(nullptr);
    publisher.blockDone();

    CHECK(publisher.acquire() == nullptr);
    CHECK(publisher.collect() == 0);
    CHECK(live == 0);
}

TEST_CASE("Clearing and destroying the publisher delete every snapshot", "[audio][snapshot]")
{
    std::atomic<int> live{0};
    {
        SnapshotPublisher<Counted> publisher;
        publisher.publish(std::make_unique<const Counted>(1, live));
        publisher.publish(std::make_unique<const Counted>(2, live));
        publisher.clear();
        CHECK(live == 0);
        publisher.publish(std::make_unique<const Counted>(3, live));
    }
    CHECK(live == 0);
}

TEST_CASE("An audio thread never sees a deleted snapshot while the main thread publishes and collects",
    "[audio][snapshot][concurrency]")
{
    std::atomic<int> live{0};
    SnapshotPublisher<Counted> publisher;
    publisher.publish(std::make_unique<const Counted>(0, live));
    std::atomic<bool> stop{false};
    std::int64_t checksum = 0;

    std::thread audio{[&] {
        while (!stop.load(std::memory_order_relaxed)) {
            const Counted* const snapshot = publisher.acquire();
            checksum += snapshot->value; // ASan/TSan report a use after delete or an unordered read here
            publisher.blockDone();
        }
    }};
    for (int i = 1; i <= 5'000; ++i) {
        publisher.publish(std::make_unique<const Counted>(i, live));
        publisher.collect();
    }
    stop.store(true, std::memory_order_relaxed);
    audio.join();
    // Snapshots retired after the audio thread's last block wait for its next one: run that block here.
    [[maybe_unused]] const Counted* const last = publisher.acquire();
    publisher.blockDone();
    publisher.collect();

    CHECK(checksum >= 0);
    CHECK(live == 1); // only the current one
}
