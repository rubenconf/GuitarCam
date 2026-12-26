// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/video/PhoneSession.h"

#include "support/FakePhoneServer.h"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <thread>
#include <vector>

using gc::test::FakePhone;
using gc::video::BatchAnswer;
using gc::video::PhoneSession;
using namespace std::chrono_literals;

namespace {

constexpr std::int64_t millisecond = 1'000'000;
constexpr std::int64_t second = 1'000 * millisecond;
const gc::video::CameraMode wanted{.width = 1920,
    .height = 1080,
    .fps = {.numerator = 30, .denominator = 1},
    .format = gc::video::PixelFormat::H264,
    .formatName = "H.264"};

struct Conversation {
    std::atomic<std::int64_t> now{50'000 * second};
    PhoneSession session{[this] { return now.load(); }};
    gc::VideoTap tap{PhoneSession::tapFrames};
    FakePhone phone{session};

    Conversation() { session.begin(); }

    std::vector<gc::TimedPacket> received()
    {
        std::vector<gc::TimedPacket> packets;
        while (auto* packet = tap.packets.front()) {
            packets.push_back(std::move(*packet));
            tap.packets.pop();
        }
        return packets;
    }
};

} // namespace

TEST_CASE("A phone is connected once the clocks are known, until it goes silent", "[video][phone]")
{
    Conversation talk;
    CHECK_FALSE(talk.session.status().connected);
    talk.session.introduce({.page = "page-1", .name = "Test Phone", .width = 1080, .height = 1920, .h264 = true});
    CHECK_FALSE(talk.session.status().connected);
    talk.phone.connect();
    REQUIRE(talk.session.status().connected);
    CHECK(talk.session.status().phone.name == "Test Phone");

    talk.now += 6 * second;
    CHECK_FALSE(talk.session.status().connected);
    talk.phone.askTime();
    CHECK(talk.session.status().connected);
}

TEST_CASE("A phone that says it is done before the end of the take is not believed", "[video][phone]")
{
    Conversation talk;
    talk.phone.connect();
    const std::int64_t start = talk.now;
    talk.session.startRecording(talk.tap, start);
    talk.now += 10 * second;
    talk.session.stopRecording(start + (10 * second));

    SECTION("its camera stopped long before")
    {
        REQUIRE(talk.phone.send(1, 0, {start, start + (4 * second)}, true) == BatchAnswer::Stored);
        CHECK(talk.session.endMissing());
    }
    SECTION("it never sent a frame")
    {
        REQUIRE(talk.phone.send(1, 0, {}, true) == BatchAnswer::Stored);
        CHECK(talk.session.endMissing());
    }
    SECTION("the last frame is the one before the end")
    {
        REQUIRE(talk.phone.send(1, 0, {start, start + (9'970 * millisecond)}, true) == BatchAnswer::Stored);
        CHECK_FALSE(talk.session.endMissing());
    }
    CHECK_FALSE(talk.session.receiving()); // nothing more will come, either way
}

TEST_CASE("Only the last page that connected is heard", "[video][phone]")
{
    Conversation talk;
    talk.phone.connect();
    FakePhone other{talk.session, "page-2"};
    other.connect();
    CHECK_FALSE(talk.phone.show());
    CHECK_FALSE(talk.phone.order().has_value());
    CHECK(other.show());

    talk.session.end();
    CHECK_FALSE(other.show());
}

TEST_CASE("A take is asked for in the phone's time and comes back in the PC's", "[video][phone]")
{
    Conversation talk;
    talk.phone.connect();
    REQUIRE(talk.phone.order().has_value());
    CHECK(talk.phone.order()->take == 0);

    const std::int64_t start = talk.now;
    talk.session.startRecording(talk.tap, start);
    const auto order = talk.phone.order().value();
    CHECK(order.take == 1);
    CHECK(std::abs(FakePhone::toHost(order.fromUs) - start) <= 1'000);
    CHECK_FALSE(order.untilUs.has_value());

    CHECK(
        talk.phone.send(1, 0, {start - (500 * millisecond), start + (33 * millisecond)}, false) == BatchAnswer::Stored);
    auto packets = talk.received();
    REQUIRE(packets.size() == 2);
    CHECK(std::abs(packets[0].timeNs - (start - (500 * millisecond))) <= 1'000);
    CHECK(packets[0].key);
    CHECK_FALSE(packets[1].key);

    talk.now += 3 * second;
    talk.session.stopRecording(start + (3 * second));
    CHECK(std::abs(FakePhone::toHost(talk.phone.order()->untilUs.value()) - (start + (3 * second))) <= 1'000);
    CHECK(talk.session.receiving());
    CHECK(talk.phone.send(1, 1, {start + (2 * second)}, true) == BatchAnswer::Stored);
    CHECK_FALSE(talk.session.receiving());
    CHECK(talk.received().size() == 1);

    talk.session.release();
    CHECK(talk.phone.order()->take == 0);
    CHECK(talk.phone.send(1, 2, {start}, true) == BatchAnswer::Unwanted);
}

TEST_CASE("A batch sent again is stored once, and a hole ends the video", "[video][phone]")
{
    Conversation talk;
    talk.phone.connect();
    talk.session.startRecording(talk.tap, talk.now);
    CHECK(talk.phone.send(1, 0, {talk.now}, false) == BatchAnswer::Stored);
    CHECK(talk.phone.send(1, 0, {talk.now}, false) == BatchAnswer::Stored);
    CHECK(talk.received().size() == 1);
    CHECK(talk.phone.send(1, 2, {talk.now}, false) == BatchAnswer::Unwanted);
    CHECK(talk.phone.send(7, 1, {talk.now}, false) == BatchAnswer::Unwanted);
}

TEST_CASE("When the PC has no room the phone keeps the batch and tries again", "[video][phone]")
{
    Conversation talk;
    talk.phone.connect();
    talk.session.startRecording(talk.tap, talk.now);
    const std::vector<std::int64_t> many(PhoneSession::maxBatchFrames, talk.now.load());
    std::uint64_t batch = 0;
    while (talk.phone.send(1, batch, many, false) == BatchAnswer::Stored) {
        ++batch;
    }
    CHECK(batch == 4);
    CHECK(talk.tap.dropped == 0);
    CHECK(talk.received().size() == 4 * many.size());
    CHECK(talk.phone.send(1, batch, many, false) == BatchAnswer::Stored);
}

TEST_CASE("After Stop, a phone that sends nothing is given up", "[video][phone]")
{
    Conversation talk;
    talk.phone.connect();
    talk.session.startRecording(talk.tap, talk.now);
    talk.now += 60 * second; // however long the take is
    CHECK(talk.session.receiving());
    talk.session.stopRecording(talk.now);
    talk.now += 19 * second;
    talk.phone.askTime();
    CHECK(talk.phone.send(1, 0, {talk.now}, false) == BatchAnswer::Stored); // slow, but it comes
    talk.now += 19 * second;
    CHECK(talk.session.receiving());
    talk.now += 2 * second;
    CHECK_FALSE(talk.session.receiving());
}

TEST_CASE("A page opened during a take cannot go on with it", "[video][phone]")
{
    Conversation talk;
    talk.phone.connect();
    talk.session.startRecording(talk.tap, talk.now);
    FakePhone reloaded{talk.session, "page-2"};
    reloaded.connect();
    CHECK_FALSE(talk.session.receiving());
    CHECK(reloaded.order()->take == 0);
    CHECK(reloaded.send(1, 0, {talk.now}, false) == BatchAnswer::Unwanted);
}

TEST_CASE("Frames the phone could not keep count as dropped, once", "[video][phone]")
{
    Conversation talk;
    talk.phone.connect();
    talk.session.startRecording(talk.tap, talk.now);
    talk.phone.report({.fps = 30.0, .waitingSeconds = 1.0, .skippedFrames = 3});
    talk.phone.report({.fps = 29.0, .waitingSeconds = 2.0, .skippedFrames = 3});
    CHECK(talk.tap.dropped == 3);
    CHECK(talk.session.status().report.fps == 29.0);
}

TEST_CASE("A waiting phone gets a new order at once, and is let go at the end", "[video][phone][concurrency]")
{
    Conversation talk;
    talk.phone.connect();
    const auto known = talk.phone.order()->revision;
    std::atomic<std::uint64_t> take{0};
    std::atomic<bool> letGo{false};
    {
        const std::jthread waiting{[&] {
            take = talk.session.order("page-1", known, 10s).value_or(gc::video::PhoneOrder{}).take;
            const auto present = talk.phone.order()->revision;
            letGo = !talk.session.order("page-1", present, 10s).has_value();
        }};
        std::this_thread::sleep_for(20ms);
        talk.session.startRecording(talk.tap, talk.now);
        while (take == 0) {
            std::this_thread::yield();
        }
        std::this_thread::sleep_for(20ms);
        talk.session.end();
    }
    CHECK(take == 1);
    CHECK(letGo);
}

TEST_CASE("The preview reads the phone's images like a camera's", "[video][phone][concurrency]")
{
    Conversation talk;
    std::atomic<bool> opened{false};
    {
        const std::jthread preview{[&] { opened = talk.session.open("phone", wanted).has_value(); }};
        std::this_thread::sleep_for(20ms);
        CHECK_FALSE(opened);
        talk.phone.connect();
    }
    REQUIRE(opened);
    gc::video::CameraPacket packet;
    talk.phone.show(321);
    REQUIRE(talk.session.read(packet).has_value());
    CHECK(packet.data.size() == 321);

    talk.session.interrupt();
    CHECK(talk.session.read(packet).error().code == gc::ErrorCode::Cancelled);
    CHECK(talk.session.open("phone", wanted).error().code == gc::ErrorCode::Cancelled); // a stop before the open counts
    talk.session.resume();
    CHECK(talk.session.open("phone", wanted).has_value());
}
