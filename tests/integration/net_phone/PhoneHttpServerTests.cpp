// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The phone page's server, asked over this PC's internal network as a browser would.

#include "adapters/net/phone/PhoneHttpServer.h"

#include "adapters/net/phone/LocalAddress.h"
#include "adapters/net/phone/PhoneMessages.h"
#include "core/base/VideoTap.h"
#include "core/video/PhoneSession.h"
#include "core/video/VideoCapture.h"
#include "support/TemporaryDirectory.h"

#include <catch2/catch_test_macros.hpp>
#include <httplib.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

using namespace gc;
using namespace gc::adapters;
using namespace std::chrono_literals;

namespace {

constexpr auto thisPc = "127.0.0.1";

/// A frame as the page sends it.
std::string frame(std::int64_t capturedUs, bool key, std::string_view data)
{
    std::string bytes;
    const auto append = [&](std::uint64_t value, int count) {
        for (int i = 0; i < count; ++i) {
            bytes.push_back(static_cast<char>((value >> (8 * i)) & 0xFFU));
        }
    };
    append(static_cast<std::uint64_t>(capturedUs), 8);
    append(data.size(), 4);
    append(key ? 1 : 0, 4);
    return bytes.append(data);
}

struct Served {
    test::TemporaryDirectory folder;
    video::PhoneSession session{video::VideoCapture::steadyNanoseconds};
    PhoneHttpServer server{{.certificateFolder = folder.path(), .address = thisPc, .port = 0}};
    video::PhoneAddress address;
    int port{0};
    std::string key;

    Served() { open(); }

    void open()
    {
        session.begin();
        auto started = server.start(session);
        REQUIRE(started);
        address = std::move(*started);
        const auto portAt = address.url.rfind(':') + 1;
        port = std::stoi(address.url.substr(portAt));
        key = address.url.substr(address.url.find("k=") + 2);
    }

    [[nodiscard]] std::unique_ptr<httplib::SSLClient> client() const
    {
        auto asking = std::make_unique<httplib::SSLClient>(thisPc, port);
        asking->enable_server_certificate_verification(false); // CertificateTests prove the certificate
        asking->set_keep_alive(true);
        return asking;
    }
    [[nodiscard]] std::string with(std::string_view path, std::string_view rest = {}) const
    {
        return std::format("{}?k={}&p=page-1{}", path, key, rest);
    }
    void connect(httplib::SSLClient& phone) const
    {
        REQUIRE(phone.Post(with("/api/hello", "&name=Phone&width=1080&height=1920&fps=60&h264=1"))->status == 200);
        std::string previous;
        for (int i = 0; i < 8; ++i) {
            const auto sent = video::VideoCapture::steadyNanoseconds() / 1'000;
            const auto answer = phone.Get(with("/api/time", previous));
            REQUIRE(answer->status == 200);
            previous = std::format(
                "&sent={}&host={}&received={}", sent, answer->body, video::VideoCapture::steadyNanoseconds() / 1'000);
        }
        REQUIRE(session.status().connected);
    }
};

} // namespace

TEST_CASE("The page is served with the key of its code, and nothing without it", "[net][phone]")
{
    Served served;
    const auto client = served.client();
    auto& phone = *client;
    CHECK(served.key.size() == 32);
    CHECK(served.address.code.size >= 21);
    CHECK(served.address.code.dark.size() == served.address.code.size * served.address.code.size);

    const auto page = phone.Get("/?k=" + served.key);
    REQUIRE(page);
    CHECK(page->status == 200);
    CHECK(page->body.contains("Use this camera"));
    CHECK(page->get_header_value("Cache-Control") == "no-store");
    CHECK(page->get_header_value("Content-Security-Policy").starts_with("default-src 'none'"));

    for (const auto* path : {"/", "/?k=", "/?k=0123456789abcdef0123456789abcdef", "/certificate", "/api/time?p=page-1",
             "/api/commands?p=page-1"}) {
        CAPTURE(path);
        const auto answer = phone.Get(path);
        REQUIRE(answer);
        CHECK(answer->status == 403);
        CHECK_FALSE(answer->body.contains("<"));
    }
    CHECK(phone.Get("/nothing?k=" + served.key)->status == 404);
    CHECK(phone.Get("/certificate?k=" + served.key)->body.starts_with("\x30\x82")); // DER
}

TEST_CASE("The key is new every time the page is opened, and a closed page does not answer", "[net][phone]")
{
    Served served;
    const auto before = served.key;
    served.session.end();
    served.server.stop();
    CHECK_FALSE(served.client()->Get("/?k=" + before));
    served.open();
    CHECK(served.key != before);
    CHECK(served.client()->Get("/?k=" + before)->status == 403);
}

TEST_CASE("A whole take crosses the network once, in order", "[net][phone]")
{
    Served served;
    auto& session = served.session;
    const auto client = served.client();
    auto& phone = *client;
    served.connect(phone);
    CHECK(session.status().phone.name == "Phone");
    CHECK(session.status().phone.height == 1920);

    VideoTap tap{video::PhoneSession::tapFrames};
    const auto start = video::VideoCapture::steadyNanoseconds();
    session.startRecording(tap, start);
    const auto order = phone.Get(served.with("/api/commands", "&known=0"));
    REQUIRE(order->status == 200);
    CHECK(order->body.contains(R"("take":1)"));
    CHECK(order->body.contains(R"("until":null)"));

    const auto body = frame(start / 1'000, true, "first") + frame((start / 1'000) + 33'333, false, "second");
    for (int again = 0; again < 2; ++again) { // an answer lost on the way makes the phone repeat it
        CHECK(phone.Post(served.with("/api/video", "&take=1&batch=0"), body, "application/octet-stream")->body ==
            "stored");
    }
    session.stopRecording(start + 100'000'000);
    CHECK(phone.Post(served.with("/api/status", "&fps=29.5&waiting=0.7&skipped=0"))->status == 200);
    CHECK(session.status().report.waitingSeconds == 0.7);
    CHECK(session.receiving());
    CHECK(phone
              .Post(served.with("/api/video", "&take=1&batch=1&last=1"), frame((start / 1'000) + 66'666, false, "x"),
                  "application/octet-stream")
              ->body == "stored");
    CHECK_FALSE(session.receiving());

    std::string received;
    while (const auto* packet = tap.packets.front()) {
        for (const auto byte : packet->data) {
            received.push_back(static_cast<char>(byte));
        }
        CHECK(std::abs(packet->timeNs - start) < 80'000'000);
        tap.packets.pop();
    }
    CHECK(received == "firstsecondx");
    session.release();
    CHECK(
        phone.Post(served.with("/api/video", "&take=1&batch=2"), body, "application/octet-stream")->body == "unwanted");
}

TEST_CASE("What the phone's camera offers reaches the log as one plain line", "[net][phone][security]")
{
    Served served;
    const auto client = served.client();
    auto& phone = *client;
    REQUIRE(phone
                .Post(served.with("/api/hello",
                    "&width=1920&height=1080&fps=60&camera=offers%203840x2160%0Afake%20line%1B&name=iPhone"))
                ->status == 200);
    CHECK(served.session.status().phone.camera == "offers 3840x2160fake line");
    const std::string tooLong(1'000, 'a');
    REQUIRE(phone.Post(served.with("/api/hello", "&width=1920&height=1080&fps=60&camera=" + tooLong))->status == 200);
    CHECK(served.session.status().phone.camera.size() == 400);
}

TEST_CASE("Nonsense is refused", "[net][phone][security]")
{
    Served served;
    const auto client = served.client();
    auto& phone = *client;
    CHECK(phone.Post(served.with("/api/hello", "&width=99999&height=1080&fps=30"))->status == 400);
    CHECK(phone.Post(served.with("/api/hello", "&width=1920&height=1080&fps=0"))->status == 400);
    CHECK(phone.Post(served.with("/api/hello", "&width=1920&height=1080&fps=5000"))->status == 400);
    CHECK(phone.Post(served.with("/api/hello", "&width=1920&height=1080&fps=240"))->status == 200); // a fast camera
    CHECK(phone.Post(served.with("/api/hello"))->status == 400);
    served.connect(phone);
    CHECK(phone.Post(served.with("/api/video", "&take=1&batch=x"), "", "application/octet-stream")->status == 400);
    CHECK(phone.Post(served.with("/api/video", "&take=1&batch=0"), "short", "application/octet-stream")->status == 400);
    CHECK(served.client()->Get("/api/time?p=page-9&k=" + served.key)->status == 409);

    const std::string huge(9 * 1024 * 1024, 'x');
    const auto refused = served.client()->Post(served.with("/api/preview"), huge, "image/jpeg");
    CHECK((!refused || refused->status == 413));
    CHECK(phone.Get("/?k=" + served.key)->status == 200); // still there
}

TEST_CASE("Closing the page does not wait for a phone that asks for orders", "[net][phone][concurrency]")
{
    Served served;
    const auto client = served.client();
    auto& phone = *client;
    served.connect(phone);
    phone.set_read_timeout(30s);
    const auto known = served.session.order("page-1", 0, 0ms)->revision;
    const std::jthread waiting{[&] { (void)phone.Get(served.with("/api/commands", std::format("&known={}", known))); }};
    std::this_thread::sleep_for(100ms);
    const auto before = std::chrono::steady_clock::now();
    served.session.end();
    served.server.stop();
    CHECK(std::chrono::steady_clock::now() - before < 8s);
}

TEST_CASE("A taken port does not stop the page from opening", "[net][phone]")
{
    const Served first;
    test::TemporaryDirectory folder;
    video::PhoneSession session{video::VideoCapture::steadyNanoseconds};
    PhoneHttpServer second{{.certificateFolder = folder.path(), .address = thisPc, .port = first.port}};
    session.begin();
    const auto address = second.start(session);
    REQUIRE(address);
    CHECK_FALSE(address->url.contains(std::format(":{}/", first.port)));
    session.end();
}

TEST_CASE("Only addresses of a local network are answered", "[net][phone][security]")
{
    for (const auto* address : {"127.0.0.1", "10.1.2.3", "172.16.0.1", "172.31.255.1", "192.168.1.20", "169.254.3.4"}) {
        CHECK(isPrivateAddress(address));
    }
    for (const auto* address : {"8.8.8.8", "172.15.0.1", "172.32.0.1", "192.169.1.1", "", "10.1.2", "10.1.2.3.4",
             "10.1.2.300", "::1", "10.1.2.3 "}) {
        CHECK_FALSE(isPrivateAddress(address));
    }
}

TEST_CASE("Frames are read only when they are exactly what they say", "[net][phone][security]")
{
    const auto good = frame(-5, true, "abc") + frame(7, false, "d");
    const auto frames = parseFrames(good);
    REQUIRE(frames);
    REQUIRE(frames->size() == 2);
    CHECK(frames->front().capturedUs == -5);
    CHECK(frames->front().key);
    CHECK(frames->front().data.size() == 3);
    CHECK_FALSE(frames->back().key);
    CHECK(parseFrames("")->empty());
    for (std::size_t length = 1; length < good.size(); ++length) {
        if (length != 19) { // the end of the first frame
            CHECK_FALSE(parseFrames(good.substr(0, length)));
        }
    }
    CHECK_FALSE(parseFrames(frame(1, true, "")));
}
