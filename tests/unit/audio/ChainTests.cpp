// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/Chain.h"

#include "support/FakeProcessor.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <atomic>
#include <memory>
#include <utility>
#include <vector>

using gc::audio::Chain;
using gc::test::FakeProcessor;

namespace {

Chain::Slot slot(std::shared_ptr<FakeProcessor> processor, bool bypassed = false)
{
    return {.processor = std::move(processor), .bypassed = std::make_shared<std::atomic<bool>>(bypassed)};
}

} // namespace

TEST_CASE("A chain runs its processors in order over both sides", "[audio][chain]")
{
    const Chain chain{{slot(std::make_shared<FakeProcessor>(2, 2.0F)), slot(std::make_shared<FakeProcessor>(2, 3.0F))}};
    std::array<float, 4> left{1.0F, 1.0F, 1.0F, 1.0F};
    std::array<float, 4> right{0.5F, 0.5F, 0.5F, 0.5F};

    chain.process(left, right);

    CHECK(left[3] == 6.0F);
    CHECK(right[3] == 3.0F);
}

TEST_CASE("A bypassed processor is skipped", "[audio][chain]")
{
    auto bypassed = std::make_shared<FakeProcessor>(2, 2.0F);
    const Chain chain{{slot(bypassed, true), slot(std::make_shared<FakeProcessor>(2, 3.0F))}};
    std::array<float, 2> left{1.0F, 1.0F};
    std::array<float, 2> right{1.0F, 1.0F};

    chain.process(left, right);

    CHECK(left[0] == 3.0F);
    CHECK(bypassed->blocks() == 0);
}

TEST_CASE("Bypass follows the shared flag without a new chain", "[audio][chain]")
{
    const auto flag = std::make_shared<std::atomic<bool>>(false);
    const Chain chain{{{.processor = std::make_shared<FakeProcessor>(2, 2.0F), .bypassed = flag}}};
    std::array<float, 1> left{1.0F};
    std::array<float, 1> right{1.0F};

    flag->store(true);
    chain.process(left, right);
    flag->store(false);
    chain.process(left, right);

    CHECK(left[0] == 2.0F);
}

TEST_CASE("A mono processor gets both sides mixed and feeds both", "[audio][chain]")
{
    auto mono = std::make_shared<FakeProcessor>(1, 2.0F);
    const Chain chain{{slot(mono)}};
    std::array<float, 2> left{1.0F, 0.5F};
    std::array<float, 2> right{0.0F, 0.5F};

    chain.process(left, right);

    CHECK(left == std::array{1.0F, 1.0F});
    CHECK(right == left);
}
