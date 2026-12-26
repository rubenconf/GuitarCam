// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/PluginChain.h"

#include "core/base/Base64.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace gc::application {

namespace {

// Loading hints while no device runs; the engine prepares plugins for the real format when the device starts.
constexpr double fallbackSampleRate = 48'000.0;
constexpr std::size_t fallbackMaxFrames = 512;

} // namespace

std::vector<session::Session::Plugin> toSessionPlugins(const std::vector<StoredPlugin>& plugins)
{
    std::vector<session::Session::Plugin> result;
    result.reserve(plugins.size());
    for (const auto& plugin : plugins) {
        const auto& d = plugin.description;
        result.push_back({.id = d.id,
            .name = d.name,
            .vendor = d.vendor,
            .version = d.version,
            .format = d.format,
            .file = d.file,
            .hostData = d.hostData,
            .bypassed = plugin.bypassed,
            .state = toBase64(plugin.state)});
    }
    return result;
}

std::vector<StoredPlugin> pluginsFromSession(const std::vector<session::Session::Plugin>& plugins)
{
    std::vector<StoredPlugin> result;
    result.reserve(plugins.size());
    for (const auto& plugin : plugins) {
        StoredPlugin stored;
        stored.description.id = plugin.id;
        stored.description.name = plugin.name;
        stored.description.vendor = plugin.vendor;
        stored.description.version = plugin.version;
        stored.description.format = plugin.format;
        stored.description.file = plugin.file;
        stored.description.hostData = plugin.hostData;
        stored.bypassed = plugin.bypassed;
        stored.state = fromBase64(plugin.state).value_or(std::vector<std::byte>{});
        result.push_back(std::move(stored));
    }
    return result;
}

PluginChain::PluginChain(plugins::PluginHost& host, audio::AudioEngine& engine, Log& log, audio::TrackId track)
    : host_(host)
    , engine_(engine)
    , log_(log)
    , track_(track)
{}

PluginChain::~PluginChain()
{
    // Destroyed after the audio device has stopped (see AppController::Running): the plugins go now, on the main
    // thread, while their host is still there, each after its editor.
    closeEditors();
    slots_.clear();
    engine_.clearTrackChain(track_);
}

void PluginChain::closeEditors()
{
    for (const auto& slot : slots_) {
        if (slot.instance != nullptr) {
            host_.closeEditor(*slot.instance);
        }
    }
}

Expected<std::shared_ptr<plugins::PluginInstance>> PluginChain::load(const plugins::PluginDescription& description)
{
    const auto format = engine_.format();
    auto loaded = host_.load(description, format.sampleRate > 0.0 ? format.sampleRate : fallbackSampleRate,
        format.maxBlockFrames > 0 ? format.maxBlockFrames : fallbackMaxFrames);
    if (!loaded) {
        log_.warn("Could not load plugin '{}' ({}: {})", description.name, toString(loaded.error().code),
            loaded.error().message);
        return std::unexpected(std::move(loaded.error()));
    }
    log_.info(
        "Loaded plugin '{}' ({} {}, {})", description.name, description.vendor, description.version, description.file);
    return std::shared_ptr<plugins::PluginInstance>{std::move(*loaded)};
}

Expected<void> PluginChain::add(const plugins::PluginDescription& description)
{
    finishRestore();
    auto instance = load(description);
    if (!instance) {
        return std::unexpected(std::move(instance.error()));
    }
    const bool hasEditor = (*instance)->hasEditor();
    Slot slot{.stored = {.description = description, .bypassed = false, .state = (*instance)->state()},
        .instance = std::move(*instance),
        .bypass = std::make_shared<std::atomic<bool>>(false),
        .loadError = {},
        .hasEditor = hasEditor,
        .restorePending = false};
    slots_.push_back(std::move(slot));
    publish();
    return {};
}

void PluginChain::remove(std::size_t slot)
{
    if (slot >= slots_.size()) {
        return;
    }
    finishRestore();
    log_.info("Removed plugin '{}'", slots_[slot].stored.description.name);
    if (slots_[slot].instance != nullptr) {
        host_.closeEditor(*slots_[slot].instance);
    }
    slots_.erase(slots_.begin() + static_cast<std::ptrdiff_t>(slot));
    publish();
}

void PluginChain::move(std::size_t from, std::size_t to)
{
    if (from >= slots_.size() || to >= slots_.size() || from == to) {
        return;
    }
    finishRestore();
    const auto first = slots_.begin();
    if (from < to) {
        std::rotate(first + static_cast<std::ptrdiff_t>(from), first + static_cast<std::ptrdiff_t>(from) + 1,
            first + static_cast<std::ptrdiff_t>(to) + 1);
    } else {
        std::rotate(first + static_cast<std::ptrdiff_t>(to), first + static_cast<std::ptrdiff_t>(from),
            first + static_cast<std::ptrdiff_t>(from) + 1);
    }
    publish();
}

void PluginChain::setBypassed(std::size_t slot, bool bypassed)
{
    if (slot >= slots_.size()) {
        return;
    }
    slots_[slot].stored.bypassed = bypassed;
    slots_[slot].bypass->store(bypassed, std::memory_order_relaxed);
}

void PluginChain::restore(const std::vector<StoredPlugin>& stored, bool bypassAll)
{
    closeEditors();
    slots_.clear();
    for (const auto& plugin : stored) {
        Slot slot{.stored = plugin,
            .instance = nullptr,
            .bypass = std::make_shared<std::atomic<bool>>(false),
            .loadError = {},
            .hasEditor = false,
            .restorePending = false};
        slot.stored.bypassed = plugin.bypassed || bypassAll;
        slot.bypass->store(slot.stored.bypassed, std::memory_order_relaxed);
        if (auto instance = load(plugin.description)) {
            slot.instance = std::move(*instance);
            slot.restorePending = true;
        } else {
            slot.loadError = std::move(instance.error());
        }
        slots_.push_back(std::move(slot));
    }
    if (!restoring()) {
        publish();
    }
}

void PluginChain::finishRestore()
{
    if (!restoring()) {
        return;
    }
    for (auto& slot : slots_) {
        if (std::exchange(slot.restorePending, false)) {
            if (!slot.stored.state.empty()) {
                slot.instance->restoreState(slot.stored.state);
            }
            slot.hasEditor = slot.instance->hasEditor();
        }
    }
    publish();
}

bool PluginChain::restoring() const noexcept
{
    return std::ranges::any_of(slots_, &Slot::restorePending);
}

bool PluginChain::captureStates()
{
    bool changed = false;
    for (auto& slot : slots_) {
        if (slot.instance == nullptr || slot.restorePending) {
            continue; // a missing plugin, or one without its state yet, keeps the state it was saved with
        }
        auto state = slot.instance->state();
        if (state != slot.stored.state) {
            slot.stored.state = std::move(state);
            changed = true;
        }
    }
    return changed;
}

std::vector<StoredPlugin> PluginChain::stored() const
{
    std::vector<StoredPlugin> result;
    result.reserve(slots_.size());
    std::ranges::transform(slots_, std::back_inserter(result), &Slot::stored);
    return result;
}

std::size_t PluginChain::latencyFrames() const
{
    std::size_t total = 0;
    for (const auto& slot : slots_) {
        if (slot.instance != nullptr && !slot.stored.bypassed) {
            total += slot.instance->latencyFrames();
        }
    }
    return total;
}

void PluginChain::collect()
{
    engine_.collectRetired();
}

void PluginChain::publish()
{
    std::vector<audio::Chain::Slot> chain;
    for (const auto& slot : slots_) {
        if (slot.instance != nullptr) {
            chain.push_back({.processor = slot.instance, .bypassed = slot.bypass});
        }
    }
    engine_.setTrackChain(std::move(chain), track_);
}

} // namespace gc::application
