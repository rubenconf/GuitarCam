// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/ports/PhoneServer.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gc::test {

/// A server without a network: the test is the phone and talks to `session` itself.
class FakePhoneServer final : public video::PhoneServer {
public:
    Expected<video::PhoneAddress> start(video::PhoneSession& served) override
    {
        if (failure) {
            return std::unexpected(*failure);
        }
        session = &served;
        ++starts;
        return video::PhoneAddress{.url = "https://192.0.2.1/", .code = {.size = 1, .dark = {true}}};
    }
    void stop() override { session = nullptr; }

    std::optional<Error> failure;
    video::PhoneSession* session{nullptr}; ///< while serving
    int starts{0};
};

/// A phone with a clock of its own, which started counting at another moment than the PC's.
class FakePhone {
public:
    static constexpr std::int64_t clockDifferenceUs = 1'000'000'000;

    explicit FakePhone(video::PhoneSession& session, std::string page = "page-1")
        : session_(&session)
        , page_(std::move(page))
    {}

    /// Opens the page: introduces itself and finds out what time it is on the PC.
    void connect(bool h264 = true)
    {
        session_->introduce({.page = page_, .name = "Test Phone", .width = 1080, .height = 1920, .h264 = h264});
        for (int i = 0; i < video::PhoneClock::exchangesUntilReady + 1; ++i) {
            askTime();
        }
    }
    void askTime()
    {
        if (const auto answer = session_->time(page_, previous_)) {
            // The fake phone knows the true difference between both clocks.
            previous_ = {.sentUs = toPhone(*answer), .hostNs = *answer, .receivedUs = toPhone(*answer)};
        }
    }
    bool show(std::size_t bytes = 100)
    {
        return session_->preview(page_, std::vector<std::byte>(bytes, std::byte{0x5A}));
    }
    [[nodiscard]] std::optional<video::PhoneOrder> order()
    {
        return session_->order(page_, 0, std::chrono::milliseconds{0});
    }
    /// Sends frames of one byte, captured at these moments of the PC; the first one of the take is a key frame.
    video::BatchAnswer send(std::uint64_t take, std::uint64_t batch, const std::vector<std::int64_t>& hostNs, bool last)
    {
        video::PhoneBatch sent{.take = take, .number = batch, .last = last, .frames = {}};
        for (const auto time : hostNs) {
            sent.frames.push_back({.capturedUs = toPhone(time),
                .key = batch == 0 && sent.frames.empty(),
                .data = std::vector<std::byte>(1, std::byte{0x11})});
        }
        return session_->video(page_, std::move(sent));
    }
    bool report(const video::PhoneReport& report) { return session_->report(page_, report); }

    [[nodiscard]] static std::int64_t toPhone(std::int64_t hostNs) { return (hostNs / 1'000) - clockDifferenceUs; }
    [[nodiscard]] static std::int64_t toHost(std::int64_t phoneUs) { return (phoneUs + clockDifferenceUs) * 1'000; }

private:
    video::PhoneSession* session_;
    std::string page_;
    std::optional<video::ClockExchange> previous_;
};

} // namespace gc::test
