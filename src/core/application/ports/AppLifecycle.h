// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

namespace gc::application {

/// Driven port: control over the running application process. Main thread only.
class AppLifecycle {
public:
    AppLifecycle() = default;
    AppLifecycle(const AppLifecycle&) = delete;
    AppLifecycle& operator=(const AppLifecycle&) = delete;
    AppLifecycle(AppLifecycle&&) = delete;
    AppLifecycle& operator=(AppLifecycle&&) = delete;
    virtual ~AppLifecycle() = default;

    /// Asks the event loop to finish; shutdown happens after the current event.
    virtual void quit() = 0;
};

} // namespace gc::application
