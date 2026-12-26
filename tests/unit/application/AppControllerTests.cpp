// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "core/application/AppController.h"

#include <catch2/catch_test_macros.hpp>

namespace {

class FakeInstanceLock final : public gc::application::InstanceLock {
public:
    explicit FakeInstanceLock(bool heldElsewhere)
        : heldElsewhere_(heldElsewhere)
    {}

    bool tryAcquire() override
    {
        ++attempts_;
        return !heldElsewhere_;
    }

    [[nodiscard]] int attempts() const { return attempts_; }

private:
    bool heldElsewhere_;
    int attempts_{0};
};

class FakeLifecycle final : public gc::application::AppLifecycle {
public:
    void quit() override { ++quitRequests_; }

    [[nodiscard]] int quitRequests() const { return quitRequests_; }

private:
    int quitRequests_{0};
};

} // namespace

TEST_CASE("The first instance starts", "[application]")
{
    FakeInstanceLock lock{false};
    FakeLifecycle lifecycle;
    gc::application::AppController controller{lock, lifecycle};

    CHECK(controller.start() == gc::application::StartOutcome::Started);
    CHECK(lock.attempts() == 1);
    CHECK(lifecycle.quitRequests() == 0);
}

TEST_CASE("A second instance learns that GuitarCam is already running", "[application]")
{
    FakeInstanceLock lock{true};
    FakeLifecycle lifecycle;
    gc::application::AppController controller{lock, lifecycle};

    CHECK(controller.start() == gc::application::StartOutcome::AlreadyRunning);
}

TEST_CASE("The quit intent asks the application to finish", "[application]")
{
    FakeInstanceLock lock{false};
    FakeLifecycle lifecycle;
    gc::application::AppController controller{lock, lifecycle};

    controller.quit();

    CHECK(lifecycle.quitRequests() == 1);
}
