// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdint>
#include <deque>

namespace gc::video {

/// One question about the time: the phone asked at `sentUs` (its clock, microseconds), this PC answered at `hostNs`
/// (steady clock, nanoseconds) and the phone had the answer at `receivedUs`.
struct ClockExchange {
    std::int64_t sentUs{0};
    std::int64_t hostNs{0};
    std::int64_t receivedUs{0};
};

/// Translates between the phone's clock and this PC's. The answer to a question that went and came back fast says when
/// it was given to within half the trip; the slow ones say little, so for every moment the best question asked around
/// it decides. Asking all the time also follows the two clocks drifting apart. Not thread-safe.
class PhoneClock {
public:
    /// Exchanges needed before the clock is used.
    static constexpr int exchangesUntilReady = 5;

    void add(const ClockExchange& exchange);
    void clear();
    [[nodiscard]] bool ready() const noexcept { return exchanges_ >= exchangesUntilReady; }

    /// Both need one exchange.
    [[nodiscard]] std::int64_t hostTime(std::int64_t phoneUs) const;
    [[nodiscard]] std::int64_t phoneTime(std::int64_t hostNs) const;

private:
    /// The fastest exchange of a few seconds.
    struct Best {
        std::int64_t sinceUs{0}; ///< when those seconds started
        std::int64_t middleUs{0};
        std::int64_t halfTripNs{0};
        std::int64_t offsetNs{0}; ///< host time minus phone time
    };

    [[nodiscard]] std::int64_t offsetAt(std::int64_t phoneUs) const;

    std::deque<Best> best_;
    int exchanges_{0};
};

} // namespace gc::video
