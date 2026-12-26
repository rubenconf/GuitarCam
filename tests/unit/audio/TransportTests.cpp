// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/Transport.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <optional>

using gc::audio::Transport;
using gc::audio::TransportEvent;
using gc::audio::TransportState;

namespace {

constexpr std::array allStates{TransportState::Stopped, TransportState::Recording, TransportState::Stopping};
constexpr std::array allEvents{
    TransportEvent::Record, TransportEvent::Stop, TransportEvent::DeviceLost, TransportEvent::FilesComplete};

/// The one table of allowed transitions; every other pair leaves the state unchanged.
std::optional<TransportState> expected(TransportState from, TransportEvent event)
{
    using enum TransportState;
    if (from == Stopped && event == TransportEvent::Record) {
        return Recording;
    }
    if (from == Recording && (event == TransportEvent::Stop || event == TransportEvent::DeviceLost)) {
        return Stopping;
    }
    if (from == Stopping && event == TransportEvent::FilesComplete) {
        return Stopped;
    }
    return std::nullopt;
}

/// A transport driven into `state` through allowed events.
Transport in(TransportState state)
{
    Transport transport;
    if (state != TransportState::Stopped) {
        REQUIRE(transport.handle(TransportEvent::Record));
    }
    if (state == TransportState::Stopping) {
        REQUIRE(transport.handle(TransportEvent::Stop));
    }
    REQUIRE(transport.state() == state);
    return transport;
}

} // namespace

TEST_CASE("Every event in every state follows the transition table", "[audio][transport]")
{
    for (const auto from : allStates) {
        for (const auto event : allEvents) {
            auto transport = in(from);
            const auto to = expected(from, event);
            CAPTURE(static_cast<int>(from), static_cast<int>(event));
            CHECK(transport.handle(event) == to.has_value());
            CHECK(transport.state() == to.value_or(from));
        }
    }
}

TEST_CASE("Structure is locked only while recording; a new take waits for the last one's files", "[audio][transport]")
{
    CHECK(in(TransportState::Stopped).structuralChangesAllowed());
    CHECK_FALSE(in(TransportState::Recording).structuralChangesAllowed());
    CHECK(in(TransportState::Stopping).structuralChangesAllowed());

    CHECK(in(TransportState::Stopped).canRecord());
    CHECK_FALSE(in(TransportState::Recording).canRecord());
    CHECK_FALSE(in(TransportState::Stopping).canRecord());
}

TEST_CASE("A full take goes round to stopped", "[audio][transport]")
{
    Transport transport;
    CHECK(transport.handle(TransportEvent::Record));
    CHECK(transport.handle(TransportEvent::DeviceLost));
    CHECK(transport.handle(TransportEvent::FilesComplete));
    CHECK(transport.state() == TransportState::Stopped);
    CHECK(transport.handle(TransportEvent::Record));
}
