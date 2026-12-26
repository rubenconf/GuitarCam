// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/plugins/ports/PluginHost.h"
#include "support/FakePluginInstance.h"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace gc::test {

/// A plugin host whose scans finish when the test says so and whose plugins are `FakePluginInstance`s.
/// Plugins marked missing cannot be loaded (NotFound).
class FakePluginHost final : public plugins::PluginHost {
public:
    void scan(std::vector<std::string> skipFiles, ProgressCallback onProgress, DoneCallback onDone) override
    {
        if (scanning_) {
            return;
        }
        scanning_ = true;
        ++scans_;
        skipped_ = std::move(skipFiles);
        onProgress_ = std::move(onProgress);
        onDone_ = std::move(onDone);
    }

    void scanFile(std::string file, DoneCallback onDone) override
    {
        if (scanning_) {
            return;
        }
        scanning_ = true;
        scannedFile_ = std::move(file);
        onProgress_ = [](const plugins::ScanProgress&) {};
        onDone_ = std::move(onDone);
    }

    void cancelScan() override
    {
        scanning_ = false;
        onDone_ = {};
    }

    [[nodiscard]] bool scanning() const override { return scanning_; }

    [[nodiscard]] Expected<std::unique_ptr<plugins::PluginInstance>> load(
        const plugins::PluginDescription& description, double sampleRate, std::size_t maxFrames) override
    {
        ++loads_;
        lastRate_ = sampleRate;
        lastFrames_ = maxFrames;
        if (std::ranges::contains(missing_, description.id)) {
            return std::unexpected(
                Error{.code = ErrorCode::NotFound, .message = "not installed", .context = description.file});
        }
        auto instance = std::make_unique<FakePluginInstance>(description, 2, latency_);
        created_.push_back(instance.get());
        return instance;
    }

    void openEditor(plugins::PluginInstance& instance, std::function<void()> onClosedByUser) override
    {
        editors_.emplace_back(&instance, std::move(onClosedByUser));
    }

    void closeEditor(const plugins::PluginInstance& instance) override
    {
        std::erase_if(editors_, [&](const auto& editor) { return editor.first == &instance; });
    }

    [[nodiscard]] bool editorOpen(const plugins::PluginInstance& instance) const override
    {
        return std::ranges::any_of(editors_, [&](const auto& editor) { return editor.first == &instance; });
    }

    // --- test controls ---
    void setMissing(std::vector<std::string> ids) { missing_ = std::move(ids); }
    void setLatency(std::size_t frames) { latency_ = frames; }
    /// The player closes the editor of `instance`.
    void closeEditorByUser(const plugins::PluginInstance& instance)
    {
        const auto found =
            std::ranges::find_if(editors_, [&](const auto& editor) { return editor.first == &instance; });
        if (found != editors_.end()) {
            auto callback = std::move(found->second);
            editors_.erase(found);
            callback();
        }
    }
    [[nodiscard]] std::size_t openEditors() const { return editors_.size(); }
    /// Every instance loaded so far, in order; only valid while the instance lives.
    [[nodiscard]] const std::vector<FakePluginInstance*>& created() const { return created_; }
    void progress(const plugins::ScanProgress& step) const { onProgress_(step); }
    void finishScan(plugins::ScanResult result)
    {
        scanning_ = false;
        auto done = std::exchange(onDone_, {});
        if (done) {
            done(std::move(result));
        }
    }

    [[nodiscard]] int scans() const { return scans_; }
    [[nodiscard]] int loads() const { return loads_; }
    [[nodiscard]] const std::vector<std::string>& skipped() const { return skipped_; }
    [[nodiscard]] const std::string& scannedFile() const { return scannedFile_; }
    [[nodiscard]] double lastRate() const { return lastRate_; }
    [[nodiscard]] std::size_t lastFrames() const { return lastFrames_; }

private:
    std::vector<std::string> missing_;
    std::size_t latency_{64};
    std::vector<FakePluginInstance*> created_;
    std::vector<std::pair<const plugins::PluginInstance*, std::function<void()>>> editors_;
    bool scanning_{false};
    int scans_{0};
    int loads_{0};
    double lastRate_{0.0};
    std::size_t lastFrames_{0};
    std::vector<std::string> skipped_;
    std::string scannedFile_;
    ProgressCallback onProgress_;
    DoneCallback onDone_;
};

/// A plugin description as the fake host and the catalogue tests use it.
inline plugins::PluginDescription fakePlugin(const std::string& name)
{
    plugins::PluginDescription description;
    description.id = "fake-" + name;
    description.name = name;
    description.vendor = "Fake Vendor";
    description.version = "1.0";
    description.format = "Fake";
    description.file = "/plugins/" + name + ".fake";
    description.hostData = "<fake/>";
    return description;
}

} // namespace gc::test
