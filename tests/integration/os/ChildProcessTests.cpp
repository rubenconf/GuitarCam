// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// ChildProcess against a real program (tests/support/ChildHelper.cpp) and the real ffmpeg: separate streams, exit
// codes, Unicode paths and arguments, cancel.

#include "adapters/os/ChildProcess.h"

#include "support/TemporaryDirectory.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

using gc::adapters::ChildProcess;

namespace {

/// The helper's path, set by CMake.
std::string helper()
{
    return GC_CHILD_HELPER_PATH;
}

std::string utf8(const std::filesystem::path& path)
{
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

struct Run {
    std::vector<std::string> lines;
    gc::Expected<gc::adapters::ProcessOutcome> result;
};

Run run(const std::vector<std::string>& arguments, const ChildProcess::CancelCheck& cancelled = {})
{
    Run out{.lines = {}, .result = {}};
    out.result =
        ChildProcess::run(arguments, [&out](std::string_view line) { out.lines.emplace_back(line); }, cancelled);
    return out;
}

} // namespace

TEST_CASE("Output arrives line by line, stderr apart, and the exit code is kept", "[os][child_process]")
{
    const auto result = run({helper(), "args", "one", "two words"});
    REQUIRE(result.result.has_value());
    CHECK(result.result->exitCode == 3);
    CHECK(result.lines == std::vector<std::string>{"one", "two words"});
    CHECK(result.result->errorTail.starts_with("to stderr")); // "\r\n" on Windows
}

TEST_CASE("Arguments and program paths with spaces and non-ASCII characters arrive unchanged", "[os][child_process]")
{
    const gc::test::TemporaryDirectory temporary;
    // "toma ñ á 音" (u+00F1, u+00E1, u+97F3)
    const auto folder = temporary.path() / std::filesystem::path{u8"toma ñ á 音"};
    std::filesystem::create_directories(folder);
    const auto copy = folder / std::filesystem::path{helper()}.filename();
    std::filesystem::copy_file(helper(), copy);

    const std::string argument = utf8(folder / "take.mp4");
    const auto result = run({utf8(copy), "args", argument});
    REQUIRE(result.result.has_value());
    CHECK(result.result->exitCode == 3);
    CHECK(result.lines == std::vector<std::string>{argument});
}

TEST_CASE(
    "A program that writes much to stderr does not block, and only the end of stderr is kept", "[os][child_process]")
{
    const auto result = run({helper(), "flood"});
    REQUIRE(result.result.has_value());
    CHECK(result.result->exitCode == 0);
    CHECK(result.lines == std::vector<std::string>{"first", "second"});
    CHECK(result.result->errorTail.size() == ChildProcess::errorTailBytes);
    CHECK(result.result->errorTail.starts_with("eee"));
    CHECK(result.result->errorTail.ends_with("last error line"));
}

TEST_CASE("A missing program is NotFound", "[os][child_process]")
{
    const gc::test::TemporaryDirectory temporary;
    const auto result = run({utf8(temporary.path() / "no-such-program"), "args"});
    REQUIRE_FALSE(result.result.has_value());
    CHECK(result.result.error().code == gc::ErrorCode::NotFound);
}

TEST_CASE("Cancel stops a running program", "[os][child_process]")
{
    const auto started = std::chrono::steady_clock::now();
    const auto result = run({helper(), "wait"},
        [started] { return std::chrono::steady_clock::now() - started > std::chrono::milliseconds{300}; });
    const auto took = std::chrono::steady_clock::now() - started;
    REQUIRE_FALSE(result.result.has_value());
    CHECK(result.result.error().code == gc::ErrorCode::Cancelled);
    CHECK(result.lines == std::vector<std::string>{"waiting"});
    CHECK(took < std::chrono::seconds{3});
}

TEST_CASE("Without a shipped ffmpeg the one on PATH is used, and it runs", "[os][child_process][ffmpeg]")
{
    const gc::test::TemporaryDirectory temporary; // no ffmpeg in it
    const std::string ffmpeg = gc::adapters::locateFfmpeg(temporary.path());
#ifdef _WIN32
    CHECK(ffmpeg == "ffmpeg.exe");
#else
    CHECK(ffmpeg == "ffmpeg");
#endif
    const auto result = run({ffmpeg, "-hide_banner", "-version"});
    REQUIRE(result.result.has_value());
    CHECK(result.result->exitCode == 0);
    REQUIRE_FALSE(result.lines.empty());
    CHECK(result.lines.front().starts_with("ffmpeg version"));
}

TEST_CASE("A shipped ffmpeg next to the app is preferred", "[os][child_process][ffmpeg]")
{
    const gc::test::TemporaryDirectory temporary;
#ifdef _WIN32
    const auto shipped = temporary.path() / "ffmpeg.exe";
#else
    const auto shipped = temporary.path() / "ffmpeg";
#endif
    std::filesystem::copy_file(helper(), shipped);
    CHECK(gc::adapters::locateFfmpeg(temporary.path()) == utf8(shipped));
}

TEST_CASE("A program in the background runs at low priority", "[os][child_process]")
{
    const auto lines = [](gc::adapters::ProcessPriority priority) {
        std::vector<std::string> out;
        const std::vector<std::string> arguments{helper(), "priority"};
        const auto result =
            ChildProcess::run(arguments, [&out](std::string_view line) { out.emplace_back(line); }, {}, priority);
        REQUIRE(result.has_value());
        return out;
    };
    CHECK(lines(gc::adapters::ProcessPriority::Low) == std::vector<std::string>{"low"});
    CHECK(lines(gc::adapters::ProcessPriority::Normal) == std::vector<std::string>{"normal"});
}
