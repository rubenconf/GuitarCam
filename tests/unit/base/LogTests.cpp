// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/base/Log.h"

#include "support/FakeLogSink.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using Catch::Matchers::Matches;

TEST_CASE("Log writes UTC time, level and message as one line", "[base][log]")
{
    gc::test::FakeLogSink sink;
    gc::Log log{sink};

    log.info("Device {} opened at {} Hz", "Scarlett 2i2", 48000);

    const auto lines = sink.lines();
    REQUIRE(lines.size() == 1);
    CHECK_THAT(lines[0],
        Matches(R"(\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}\.\d{3}Z INFO  Device Scarlett 2i2 opened at 48000 Hz)"));
}

TEST_CASE("Log level names are aligned", "[base][log]")
{
    gc::test::FakeLogSink sink;
    gc::Log log{sink};

    log.error("e");
    log.warn("w");
    log.info("i");

    const auto lines = sink.lines();
    REQUIRE(lines.size() == 3);
    CHECK_THAT(lines[0], Matches(R"(\S+ ERROR e)"));
    CHECK_THAT(lines[1], Matches(R"(\S+ WARN  w)"));
    CHECK_THAT(lines[2], Matches(R"(\S+ INFO  i)"));
}
