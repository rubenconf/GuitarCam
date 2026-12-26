// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// The PluginInstance contract (core/plugins/ports/PluginInstance.h), run against the fake and the JUCE adapter
// (over an in-process JUCE test plugin). To add an adapter: write a fixture whose make() returns an instance that
// halves its input and reports 64 frames of latency once prepared, and add it to the list.

#include "adapters/juce/plugin_host/JucePluginInstance.h"
#include "support/AllocationGuard.h"
#include "support/FakePluginInstance.h"
#include "support/TestJucePlugin.h"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <memory>
#include <vector>

using gc::plugins::Layout;

namespace {

gc::plugins::PluginDescription testDescription()
{
    gc::plugins::PluginDescription description;
    description.name = "Test Plugin";
    return description;
}

struct FakeFixture {
    static std::unique_ptr<gc::plugins::PluginInstance> make()
    {
        return std::make_unique<gc::test::FakePluginInstance>(testDescription());
    }
};

struct JuceFixture {
    static std::unique_ptr<gc::plugins::PluginInstance> make()
    {
        auto instance = gc::adapters::JucePluginInstance::create(
            std::make_unique<gc::test::TestJucePlugin>(std::vector{Layout{.inputs = 2, .outputs = 2}}),
            testDescription());
        REQUIRE(instance.has_value());
        return std::move(*instance);
    }
};

constexpr std::size_t maxFrames = 256;

} // namespace

TEMPLATE_TEST_CASE(
    "PluginInstance processes its channels in place once prepared", "[contract][plugins]", FakeFixture, JuceFixture)
{
    const auto plugin = TestType::make();
    REQUIRE((plugin->channels() == 1 || plugin->channels() == 2));
    plugin->prepare(48'000.0, maxFrames);
    std::array<float, maxFrames> left{};
    std::array<float, maxFrames> right{};
    left.fill(1.0F);
    right.fill(-1.0F);
    const std::array<float*, 2> channels{left.data(), right.data()};

    plugin->process(std::span{channels}.first(plugin->channels()), 100);

    CHECK(left[0] == 0.5F);
    CHECK(left[99] == 0.5F);
    CHECK(left[100] == 1.0F); // frames past the block are untouched
    plugin->release();
}

TEMPLATE_TEST_CASE(
    "PluginInstance never allocates while processing", "[contract][plugins][realtime]", FakeFixture, JuceFixture)
{
    const auto plugin = TestType::make();
    plugin->prepare(48'000.0, maxFrames);
    std::array<float, maxFrames> left{};
    std::array<float, maxFrames> right{};
    const std::array<float*, 2> channels{left.data(), right.data()};

    const gc::test::AllocationGuard guard;
    for (const std::size_t frames : {std::size_t{1}, std::size_t{64}, maxFrames}) {
        plugin->process(std::span{channels}.first(plugin->channels()), frames);
    }

    CHECK(guard.allocations() == 0);
}

TEMPLATE_TEST_CASE("PluginInstance reports its description and its latency once prepared", "[contract][plugins]",
    FakeFixture, JuceFixture)
{
    const auto plugin = TestType::make();

    plugin->prepare(44'100.0, maxFrames);

    CHECK(plugin->description().name == "Test Plugin");
    CHECK(plugin->latencyFrames() == 64);
}

TEMPLATE_TEST_CASE("A PluginInstance state restored into another instance gives the same state", "[contract][plugins]",
    FakeFixture, JuceFixture)
{
    const auto source = TestType::make();
    const auto target = TestType::make();
    auto state = source->state();
    REQUIRE_FALSE(state.empty());
    state.front() ^= std::byte{0x5A}; // a different, still well-formed state

    target->restoreState(state);

    CHECK(target->state() == state);
    CHECK(source->state() != state);
}

// --- JUCE adapter only: layout choice ---

namespace {

gc::Expected<std::unique_ptr<gc::adapters::JucePluginInstance>> withLayouts(
    std::vector<Layout> accepted, bool withSidechain = false, bool effect = true)
{
    return gc::adapters::JucePluginInstance::create(
        std::make_unique<gc::test::TestJucePlugin>(std::move(accepted), withSidechain, effect), testDescription());
}

} // namespace

TEST_CASE("The JUCE adapter takes the first layout of the track's preference the plugin accepts", "[plugins]")
{
    const Layout stereo{.inputs = 2, .outputs = 2};
    const Layout mono{.inputs = 1, .outputs = 1};
    const Layout monoToStereo{.inputs = 1, .outputs = 2};
    const Layout stereoToMono{.inputs = 2, .outputs = 1};

    CHECK(withLayouts({mono, stereo}).value()->layout() == stereo);
    CHECK(withLayouts({monoToStereo, mono}).value()->layout() == mono);
    CHECK(withLayouts({monoToStereo}).value()->layout() == monoToStereo);
    CHECK(withLayouts({stereoToMono}).value()->layout() == stereoToMono);
    CHECK(withLayouts({mono}).value()->channels() == 1);
    CHECK(withLayouts({monoToStereo}).value()->channels() == 2);
}

TEST_CASE("The JUCE adapter switches a sidechain off", "[plugins]")
{
    const auto instance = withLayouts({{.inputs = 2, .outputs = 2}}, true);

    REQUIRE(instance.has_value());
    CHECK((*instance)->plugin().getBusesLayout().inputBuses[1].isDisabled());
}

TEST_CASE("The JUCE adapter refuses plugins it cannot place in a track", "[plugins]")
{
    const auto surround = withLayouts({{.inputs = 6, .outputs = 6}});
    const auto instrument = withLayouts({{.inputs = 2, .outputs = 2}}, false, false);

    REQUIRE_FALSE(surround.has_value());
    CHECK(surround.error().code == gc::ErrorCode::Unimplemented);
    CHECK(surround.error().context == "Test Plugin");
    CHECK_FALSE(instrument.has_value());
}

TEST_CASE("A mono-in stereo-out plugin gets both sides mixed and plays on both", "[plugins]")
{
    auto instance = withLayouts({{.inputs = 1, .outputs = 2}});
    REQUIRE(instance.has_value());
    auto& plugin = **instance;
    plugin.prepare(48'000.0, 4);
    std::array<float, 4> left{1.0F, 1.0F, 1.0F, 1.0F};
    std::array<float, 4> right{0.0F, 0.0F, 0.0F, 0.0F};
    const std::array<float*, 2> channels{left.data(), right.data()};

    plugin.process(channels, 4);

    CHECK(left[0] == 0.25F); // (1 + 0) / 2, halved by the plugin
}

TEST_CASE("A stereo-in mono-out plugin is heard on both sides", "[plugins]")
{
    auto instance = withLayouts({{.inputs = 2, .outputs = 1}});
    REQUIRE(instance.has_value());
    auto& plugin = **instance;
    plugin.prepare(48'000.0, 2);
    std::array<float, 2> left{1.0F, 1.0F};
    std::array<float, 2> right{0.0F, 0.0F};
    const std::array<float*, 2> channels{left.data(), right.data()};

    plugin.process(channels, 2);

    CHECK(right == left);
}

TEST_CASE("The JUCE adapter releases a prepared plugin once", "[plugins]")
{
    auto owned = std::make_unique<gc::test::TestJucePlugin>(std::vector{Layout{.inputs = 2, .outputs = 2}});
    auto* const plugin = owned.get();
    auto instance = gc::adapters::JucePluginInstance::create(std::move(owned), testDescription());
    REQUIRE(instance.has_value());

    (*instance)->prepare(48'000.0, 64);
    (*instance)->release();
    (*instance)->release();

    CHECK(plugin->prepares() == 1);
    CHECK(plugin->releases() == 1);
}
