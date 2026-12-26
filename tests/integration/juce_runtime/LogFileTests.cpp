// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/runtime/JuceAppPaths.h"
#include "adapters/juce/runtime/JuceLogFile.h"
#include "core/base/LogRotation.h"
#include "support/TemporaryDirectory.h"
#include "support/TextFile.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

TEST_CASE("The log file of a session is created on start, with the welcome text", "[juce_runtime][log]")
{
    const gc::test::TemporaryDirectory temp;
    const auto directory = temp.path() / "logs";

    const gc::adapters::JuceLogFile log{directory, "GuitarCam 0.0.1 on Linux", 10};

    REQUIRE(fs::exists(log.file()));
    CHECK(log.file().parent_path() == directory);
    CHECK(log.file().filename().string().starts_with("GuitarCam_"));
    const auto lines = gc::test::readLines(log.file());
    CHECK(std::ranges::find(lines, "GuitarCam 0.0.1 on Linux") != lines.end());
}

TEST_CASE("Starting a session keeps the newest log files and removes the rest", "[juce_runtime][log]")
{
    const gc::test::TemporaryDirectory temp;
    for (int day = 1; day <= 12; ++day) {
        std::ofstream{temp.path() / std::format("GuitarCam_202601{:02}T090000Z.log", day)} << "old\n";
    }
    std::ofstream{temp.path() / "unrelated.txt"} << "keep me\n";

    const gc::adapters::JuceLogFile log{temp.path(), "welcome", 10};

    CHECK_FALSE(fs::exists(temp.path() / "GuitarCam_20260103T090000Z.log"));
    CHECK(fs::exists(temp.path() / "GuitarCam_20260104T090000Z.log"));
    CHECK(fs::exists(temp.path() / "unrelated.txt"));
    const auto logCount = std::ranges::count_if(fs::directory_iterator{temp.path()},
        [](const fs::directory_entry& e) { return e.path().extension() == ".log"; });
    CHECK(logCount == 10);
}

TEST_CASE("Log files work in folders with non-ASCII names", "[juce_runtime][log]")
{
    const gc::test::TemporaryDirectory temp;
    const auto directory = temp.path() / fs::path{u8"Música \U0001F3B8"};

    gc::adapters::JuceLogFile log{directory, "welcome", 10};
    log.write("line");

    REQUIRE(fs::exists(log.file()));
    CHECK(log.file().parent_path() == directory);
    CHECK(gc::test::readLines(log.file()).back() == "line");
}

TEST_CASE("App data lives in the per-user GuitarCam folder", "[juce_runtime]")
{
    const gc::adapters::JuceAppPaths paths;

    const auto directory = paths.dataDirectory();

    CHECK(directory.filename() == "GuitarCam");
    CHECK(directory.is_absolute());
}
