// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/base/LogRotation.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <string>
#include <vector>

namespace {

std::vector<std::string> sessions(int count)
{
    std::vector<std::string> names;
    for (int day = 1; day <= count; ++day) {
        names.push_back(std::format("GuitarCam_202612{:02}T090000Z.log", day));
    }
    return names;
}

} // namespace

TEST_CASE("Log file names carry the UTC start time and sort chronologically", "[base][log]")
{
    using namespace std::chrono;
    const sys_days day = 2026y / December / 11;
    const auto start = day + 14h + 35min + 2s + 900ms;

    CHECK(gc::logFileName(start) == "GuitarCam_20261211T143502Z.log");
    CHECK(gc::logFileName(start) < gc::logFileName(start + 1s));
}

TEST_CASE("Rotation keeps room for the new session", "[base][log]")
{
    const auto existing = sessions(12);

    const auto stale = gc::staleLogFiles(existing, 10);

    // 12 old + 1 new must become 10: the 3 oldest go.
    CHECK(stale == std::vector<std::string>{existing[0], existing[1], existing[2]});
}

TEST_CASE("Rotation deletes nothing while there is room", "[base][log]")
{
    CHECK(gc::staleLogFiles(sessions(9), 10).empty());
    CHECK(gc::staleLogFiles({}, 10).empty());
}

TEST_CASE("Rotation deletes the oldest first, whatever the listing order", "[base][log]")
{
    const std::vector<std::string> existing{
        "GuitarCam_20261203T090000Z.log", "GuitarCam_20261201T090000Z.log", "GuitarCam_20261202T090000Z.log"};

    CHECK(gc::staleLogFiles(existing, 2) ==
        std::vector<std::string>{"GuitarCam_20261201T090000Z.log", "GuitarCam_20261202T090000Z.log"});
}

TEST_CASE("Rotation ignores files that are not GuitarCam session logs", "[base][log]")
{
    const std::vector<std::string> existing{"notes.txt", "GuitarCam_.log", "Other_20261201T090000Z.log",
        "GuitarCam_20261201T090000Z.log.bak", "GuitarCam_20261201T090000Z.log"};

    CHECK(gc::staleLogFiles(existing, 1) == std::vector<std::string>{"GuitarCam_20261201T090000Z.log"});
}
