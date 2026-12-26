// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/audio/AudioEngine.h"
#include "core/base/Error.h"
#include "core/base/Log.h"
#include "core/plugins/PluginDescription.h"
#include "core/plugins/ports/PluginHost.h"
#include "core/plugins/ports/PluginInstance.h"
#include "core/session/Session.h"

#include <atomic>
#include <cstddef>
#include <memory>
#include <vector>

namespace gc::application {

/// One plugin of the track's chain as it is stored: enough to load it again and give it back its settings.
struct StoredPlugin {
    plugins::PluginDescription description;
    bool bypassed{false};
    std::vector<std::byte> state;

    bool operator==(const StoredPlugin&) const = default;
};

/// The chain as the session stores it (states in base64), and back. A state that is not valid base64 is dropped:
/// the plugin then starts with its defaults.
[[nodiscard]] std::vector<session::Session::Plugin> toSessionPlugins(const std::vector<StoredPlugin>& plugins);
[[nodiscard]] std::vector<StoredPlugin> pluginsFromSession(const std::vector<session::Session::Plugin>& plugins);

/// One track's plugin chain on the main thread: loads plugins through the host, hands the engine a
/// new chain after every structural change, keeps a slot for a plugin that cannot be loaded ("missing")
/// with its saved state, and captures their states (see `captureStates`).
class PluginChain {
public:
    struct Slot {
        StoredPlugin stored;                               ///< description, bypass, last captured state
        std::shared_ptr<plugins::PluginInstance> instance; ///< null when missing
        std::shared_ptr<std::atomic<bool>> bypass = std::make_shared<std::atomic<bool>>(false);
        Error loadError;            ///< why it is missing
        bool hasEditor{false};      ///< asked once, when it is ready: the question builds an editor
        bool restorePending{false}; ///< loaded, but not ready: without its saved state, not heard
    };

    PluginChain(plugins::PluginHost& host, audio::AudioEngine& engine, Log& log,
        audio::TrackId track = audio::TrackId::Instrument);
    PluginChain(const PluginChain&) = delete;
    PluginChain& operator=(const PluginChain&) = delete;
    PluginChain(PluginChain&&) = delete;
    PluginChain& operator=(PluginChain&&) = delete;
    ~PluginChain();

    /// Loads the plugin at the end of the chain. On failure nothing changes.
    Expected<void> add(const plugins::PluginDescription& description);
    void remove(std::size_t slot);
    void move(std::size_t from, std::size_t to);
    void setBypassed(std::size_t slot, bool bypassed);

    /// Rebuilds the chain from the session: each plugin is loaded with its state; one that cannot be loaded stays
    /// as a missing slot. `bypassAll` (safe mode) loads every plugin bypassed. The saved states wait for
    /// `finishRestore`, and until then the engine gets no chain.
    void restore(const std::vector<StoredPlugin>& stored, bool bypassAll);
    /// Gives the plugins their saved states and the engine the chain. A plugin still starting up on its own threads
    /// holds this call until it is ready, so it is made a while after `restore`. Nothing to do: returns at once.
    void finishRestore();
    /// Between `restore` and `finishRestore`: the chain is not heard yet.
    [[nodiscard]] bool restoring() const noexcept;
    /// Asks every loaded plugin for its state (on chain changes, editor close, quit, every 60 s while
    /// stopped). Returns whether any state changed.
    bool captureStates();
    /// The chain as it is stored (states as last captured).
    [[nodiscard]] std::vector<StoredPlugin> stored() const;

    [[nodiscard]] const std::vector<Slot>& slots() const noexcept { return slots_; }
    /// Delay added by the plugins that are on (samples at the device rate).
    [[nodiscard]] std::size_t latencyFrames() const;
    /// Regularly: lets the engine delete chains (and removed plugins) the audio thread has finished with.
    void collect();

private:
    Expected<std::shared_ptr<plugins::PluginInstance>> load(const plugins::PluginDescription& description);
    void publish();
    void closeEditors();

    plugins::PluginHost& host_;
    audio::AudioEngine& engine_;
    Log& log_;
    audio::TrackId track_;
    std::vector<Slot> slots_;
};

} // namespace gc::application
