// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The LogSink contract (core/base/ports/LogSink.h), run against the fake and every adapter.
// To add an adapter: write a fixture with sink() and writtenLines(), and add it to the type list.

#include "adapters/juce/runtime/JuceLogFile.h"
#include "support/FakeLogSink.h"
#include "support/TemporaryDirectory.h"
#include "support/TextFile.h"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <format>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace {

class FakeFixture {
public:
    gc::LogSink& sink() { return sink_; }
    [[nodiscard]] std::vector<std::string> writtenLines() const { return sink_.lines(); }

private:
    gc::test::FakeLogSink sink_;
};

class JuceLogFileFixture {
public:
    gc::LogSink& sink() { return sink_; }

    /// The lines after the header that juce::FileLogger writes when the file opens; the header ends with
    /// "Log started: <time>" and one empty line.
    [[nodiscard]] std::vector<std::string> writtenLines() const
    {
        const auto all = gc::test::readLines(sink_.file());
        const auto started =
            std::ranges::find_if(all, [](const std::string& l) { return l.starts_with("Log started: "); });
        REQUIRE(std::distance(started, all.end()) >= 2);
        REQUIRE(std::next(started)->empty());
        return {std::next(started, 2), all.end()};
    }

private:
    gc::test::TemporaryDirectory directory_;
    gc::adapters::JuceLogFile sink_{directory_.path(), "contract test", 10};
};

} // namespace

TEMPLATE_TEST_CASE("LogSink stores lines whole and in order", "[contract][log]", FakeFixture, JuceLogFileFixture)
{
    TestType fixture;

    fixture.sink().write("first");
    fixture.sink().write("second line with spaces");
    fixture.sink().write("");
    fixture.sink().write("third");

    CHECK(fixture.writtenLines() == std::vector<std::string>{"first", "second line with spaces", "", "third"});
}

TEMPLATE_TEST_CASE("LogSink keeps UTF-8 text intact", "[contract][log]", FakeFixture, JuceLogFileFixture)
{
    TestType fixture;
    const std::string text = "Caf\xc3\xa9 \xe2\x80\x93 M\xc3\xbasica \xf0\x9f\x8e\xb8";

    fixture.sink().write(text);

    CHECK(fixture.writtenLines() == std::vector<std::string>{text});
}

TEMPLATE_TEST_CASE("LogSink never interleaves lines written from several threads", "[contract][log][concurrency]",
    FakeFixture, JuceLogFileFixture)
{
    TestType fixture;
    constexpr int threadCount = 4;
    constexpr int linesPerThread = 100;

    {
        std::vector<std::jthread> writers;
        writers.reserve(threadCount);
        for (int t = 0; t < threadCount; ++t) {
            writers.emplace_back([&fixture, t] {
                for (int i = 0; i < linesPerThread; ++i) {
                    fixture.sink().write(std::format("thread {} line {:03} xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", t, i));
                }
            });
        }
    }

    auto lines = fixture.writtenLines();
    REQUIRE(lines.size() == threadCount * linesPerThread);
    for (int t = 0; t < threadCount; ++t) {
        // Each thread's lines are all present, whole, and in that thread's order.
        std::vector<std::string> ofThread;
        const auto tag = std::format("thread {} ", t);
        std::ranges::copy_if(
            lines, std::back_inserter(ofThread), [&](const std::string& l) { return l.starts_with(tag); });
        REQUIRE(ofThread.size() == linesPerThread);
        for (int i = 0; i < linesPerThread; ++i) {
            CHECK(ofThread[static_cast<std::size_t>(i)] ==
                std::format("thread {} line {:03} xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", t, i));
        }
    }
}
