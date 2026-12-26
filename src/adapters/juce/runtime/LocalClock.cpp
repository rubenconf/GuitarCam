// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/runtime/LocalClock.h"

#include <juce_core/juce_core.h>

namespace gc::adapters {

// JUCE rather than std::chrono::current_zone(), which needs a time zone database that not every system has.
std::chrono::local_seconds localNow()
{
    const auto now = ::juce::Time::getCurrentTime();
    const std::chrono::year_month_day date{std::chrono::year{now.getYear()},
        std::chrono::month{static_cast<unsigned>(now.getMonth() + 1)},
        std::chrono::day{static_cast<unsigned>(now.getDayOfMonth())}};
    return std::chrono::local_days{date} + std::chrono::hours{now.getHours()} + std::chrono::minutes{now.getMinutes()} +
        std::chrono::seconds{now.getSeconds()};
}

} // namespace gc::adapters
