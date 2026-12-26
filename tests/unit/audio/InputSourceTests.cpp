// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/audio/InputSource.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <vector>

using gc::audio::InputSource;

namespace {

constexpr std::size_t frames = 4;
const std::array<float, frames> first{0.1F, 0.2F, 0.3F, 0.4F};
const std::array<float, frames> second{-0.5F, -0.6F, -0.7F, -0.8F};
const std::array<const float*, 2> twoInputs{first.data(), second.data()};

struct Rendered {
    std::vector<float> left = std::vector<float>(frames, 9.0F);
    std::vector<float> right = std::vector<float>(frames, 9.0F);
};

Rendered render(const InputSource& source)
{
    Rendered out;
    gc::audio::renderInput(source, twoInputs, out.left, out.right);
    return out;
}

const std::vector<float> silence(frames, 0.0F);
const std::vector<float> firstChannel(first.begin(), first.end());
const std::vector<float> secondChannel(second.begin(), second.end());

} // namespace

TEST_CASE("No input gives silence on both sides", "[audio][input]")
{
    const auto out = render(InputSource::none());

    CHECK(out.left == silence);
    CHECK(out.right == silence);
}

TEST_CASE("A mono input is heard on both sides", "[audio][input]")
{
    const auto out = render(InputSource::mono(1));

    CHECK(out.left == secondChannel);
    CHECK(out.right == secondChannel);
}

TEST_CASE("A stereo pair keeps its sides", "[audio][input]")
{
    const auto out = render(InputSource::stereo(0, 1));
    const auto swapped = render(InputSource::stereo(1, 0));

    CHECK(out.left == firstChannel);
    CHECK(out.right == secondChannel);
    CHECK(swapped.left == secondChannel);
    CHECK(swapped.right == firstChannel);
}

TEST_CASE("A channel the device does not have gives silence", "[audio][input]")
{
    const auto missingMono = render(InputSource::mono(5));
    const auto halfMissing = render(InputSource::stereo(0, 7));

    CHECK(missingMono.left == silence);
    CHECK(missingMono.right == silence);
    CHECK(halfMissing.left == firstChannel);
    CHECK(halfMissing.right == silence);
}

TEST_CASE("An input source survives packing into one word", "[audio][input]")
{
    for (const auto& source : {InputSource::none(), InputSource::mono(0), InputSource::mono(63),
             InputSource::stereo(2, 3), InputSource::stereo(65'535, 65'534)}) {
        CHECK(InputSource::unpack(source.pack()) == source);
    }
}
