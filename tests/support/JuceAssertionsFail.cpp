// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// Makes every JUCE assertion (jassert) abort the test executable, so a test that breaks a JUCE contract fails
// instead of printing a line nobody reads. Compiled into the test executables of JUCE adapters; gc_juce is
// built with JUCE_LOG_ASSERTIONS=1, which sends assertions through the current juce::Logger.

#include "support/QuietAbort.h"

#include <juce_core/juce_core.h>

#include <catch2/reporters/catch_reporter_event_listener.hpp>
#include <catch2/reporters/catch_reporter_registrars.hpp>

#include <array>
#include <iostream>

namespace {

/// Assertions that report the machine or a third-party plugin, not a broken contract (JUCE 9.0.7 lines; re-check when
/// JUCE changes).
struct Tolerated {
    const char* where;
    const char* reason;
};
constexpr std::array tolerated{
    Tolerated{.where = "juce_Midi_linux.cpp:539",
        .reason = "no ALSA sequencer (/dev/snd/seq), e.g. CI machines and containers"},
    Tolerated{.where = "juce_VST3PluginFormatImpl.h:3517",
        .reason = "a VST3 plugin asked for a restart from a non-UI thread (plugin bug that JUCE copes with; Surge XT)"},
};

class AbortOnAssertion final : public juce::Logger {
    void logMessage(const juce::String& message) override
    {
        std::cerr << message << '\n';
        if (!message.startsWith("JUCE Assertion failure")) {
            return;
        }
        for (const auto& entry : tolerated) {
            if (message.endsWith(entry.where)) {
                std::cerr << "(tolerated: " << entry.reason << ")\n";
                return;
            }
        }
        std::cerr << "A JUCE assertion failed: the test broke a JUCE contract (see the line above).\n";
        gc::test::quietAbort();
    }
};

class InstallAssertionLogger final : public Catch::EventListenerBase {
public:
    using Catch::EventListenerBase::EventListenerBase;

    void testRunStarting(const Catch::TestRunInfo& /*info*/) override { juce::Logger::setCurrentLogger(&logger_); }
    void testRunEnded(const Catch::TestRunStats& /*stats*/) override { juce::Logger::setCurrentLogger(nullptr); }

private:
    AbortOnAssertion logger_;
};

} // namespace

CATCH_REGISTER_LISTENER(InstallAssertionLogger)
