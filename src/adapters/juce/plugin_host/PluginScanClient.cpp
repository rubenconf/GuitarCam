// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/plugin_host/PluginScanClient.h"

#include "adapters/juce/plugin_host/PluginScanWorker.h"

#include <utility>

namespace gc::adapters {

/// One worker process. Messages arrive on JUCE's connection thread; the scan thread waits for them.
class PluginScanClient::Connection final : private ::juce::ChildProcessCoordinator {
public:
    [[nodiscard]] bool start(const ::juce::File& executable)
    {
        return launchWorkerProcess(executable, pluginScanWorkerId, 0, 0);
    }

    [[nodiscard]] bool send(const ::juce::MemoryBlock& message)
    {
        const std::scoped_lock lock{mutex_};
        answer_.reset();
        return sendMessageToWorker(message);
    }

    enum class Wait : std::uint8_t { Answered, Lost, Pending };

    struct Event {
        Wait wait{Wait::Pending};
        ::juce::MemoryBlock answer; ///< when Answered
    };

    /// Waits up to `step` for an answer or a lost connection.
    Event wait(std::chrono::milliseconds step)
    {
        std::unique_lock lock{mutex_};
        changed_.wait_for(lock, step, [this] { return answer_.has_value() || lost_; });
        if (answer_.has_value()) {
            Event event{.wait = Wait::Answered, .answer = std::move(*answer_)};
            answer_.reset();
            return event;
        }
        return {.wait = lost_ ? Wait::Lost : Wait::Pending, .answer = {}};
    }

    ~Connection() override = default; // ~ChildProcessCoordinator kills the worker

    Connection() = default;
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;
    Connection(Connection&&) = delete;
    Connection& operator=(Connection&&) = delete;

private:
    void handleMessageFromWorker(const ::juce::MemoryBlock& message) override
    {
        const std::scoped_lock lock{mutex_};
        answer_ = message;
        changed_.notify_one();
    }

    void handleConnectionLost() override
    {
        const std::scoped_lock lock{mutex_};
        lost_ = true;
        changed_.notify_one();
    }

    std::mutex mutex_;
    std::condition_variable changed_;
    std::optional<::juce::MemoryBlock> answer_;
    bool lost_{false};
};

PluginScanClient::PluginScanClient(::juce::File workerExecutable, std::chrono::milliseconds timeout)
    : workerExecutable_{std::move(workerExecutable)}
    , timeout_{timeout}
{}

PluginScanClient::~PluginScanClient() = default;

PluginScanClient::Answer PluginScanClient::scan(
    const scanprotocol::Request& request, const std::function<bool()>& cancelled)
{
    if (connection_ == nullptr) {
        if (!workerExecutable_.existsAsFile()) {
            return {.outcome = Outcome::NotStarted, .found = {}};
        }
        connection_ = std::make_unique<Connection>();
        if (!connection_->start(workerExecutable_)) {
            connection_.reset();
            return {.outcome = Outcome::NotStarted, .found = {}};
        }
    }
    if (!connection_->send(scanprotocol::encodeRequest(request))) {
        connection_.reset();
        return {.outcome = Outcome::Crashed, .found = {}};
    }

    constexpr std::chrono::milliseconds step{50};
    const auto deadline = std::chrono::steady_clock::now() + timeout_;
    for (;;) {
        auto event = connection_->wait(step);
        switch (event.wait) {
        case Connection::Wait::Answered: {
            auto found = scanprotocol::decodeResponse(event.answer);
            if (!found) {
                connection_.reset();
                return {.outcome = Outcome::Crashed, .found = {}};
            }
            return {.outcome = Outcome::Scanned, .found = std::move(*found)};
        }
        case Connection::Wait::Lost: connection_.reset(); return {.outcome = Outcome::Crashed, .found = {}};
        case Connection::Wait::Pending: break;
        }
        if (cancelled()) {
            connection_.reset();
            return {.outcome = Outcome::Cancelled, .found = {}};
        }
        if (std::chrono::steady_clock::now() >= deadline) {
            connection_.reset(); // kills the hung worker
            return {.outcome = Outcome::TimedOut, .found = {}};
        }
    }
}

} // namespace gc::adapters
