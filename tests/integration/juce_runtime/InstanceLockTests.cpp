// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// JuceInstanceLock across real processes: POSIX record locks never conflict inside one process, so the
// competing instance is this executable started again in "--try-instance-lock <name>" mode.

#include "adapters/juce/runtime/JuceInstanceLock.h"

#include <juce_core/juce_core.h>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <iostream>
#include <span>
#include <string>
#include <string_view>

namespace {

constexpr const char* tryLockFlag = "--try-instance-lock";

/// Starts this executable as another process that tries to take `name`; returns what it printed.
std::string otherProcessTries(const std::string& name)
{
    const auto self = juce::File::getSpecialLocation(juce::File::currentExecutableFile).getFullPathName();
    juce::ChildProcess child;
    REQUIRE(child.start(juce::StringArray{self, tryLockFlag, juce::String{name}}, juce::ChildProcess::wantStdOut));
    auto output = child.readAllProcessOutput().trim().toStdString();
    REQUIRE(child.waitForProcessToFinish(10'000));
    return output;
}

std::string uniqueLockName()
{
    return "GuitarCam-test-" + juce::Uuid().toString().toStdString();
}

} // namespace

TEST_CASE("The instance lock is free when no other process holds it", "[juce_runtime][process]")
{
    CHECK(otherProcessTries(uniqueLockName()) == "acquired");
}

TEST_CASE("Another process cannot take the instance lock while it is held", "[juce_runtime][process]")
{
    const auto name = uniqueLockName();
    gc::adapters::JuceInstanceLock lock{name};
    REQUIRE(lock.tryAcquire());

    CHECK(otherProcessTries(name) == "busy");
}

TEST_CASE("The instance lock is released when its holder is destroyed", "[juce_runtime][process]")
{
    const auto name = uniqueLockName();
    {
        gc::adapters::JuceInstanceLock lock{name};
        REQUIRE(lock.tryAcquire());
    }

    CHECK(otherProcessTries(name) == "acquired");
}

TEST_CASE("Taking the instance lock again in the same process keeps it held", "[juce_runtime]")
{
    const auto name = uniqueLockName();
    gc::adapters::JuceInstanceLock lock{name};

    CHECK(lock.tryAcquire());
    CHECK(lock.tryAcquire());
    CHECK(otherProcessTries(name) == "busy");
}

int main(int argc, char* argv[])
{
    const std::span arguments{argv, static_cast<std::size_t>(argc)};
    if (arguments.size() == 3 && std::string_view{arguments[1]} == tryLockFlag) {
        gc::adapters::JuceInstanceLock lock{arguments[2]};
        std::cout << (lock.tryAcquire() ? "acquired" : "busy") << std::flush;
        return 0;
    }
    return Catch::Session().run(argc, argv);
}
