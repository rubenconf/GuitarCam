// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/application/AppState.h"

namespace gc::application {

/// Driven port: receives a new `AppState` whenever it changes. Main thread only.
class AppStateObserver {
public:
    AppStateObserver() = default;
    AppStateObserver(const AppStateObserver&) = delete;
    AppStateObserver& operator=(const AppStateObserver&) = delete;
    AppStateObserver(AppStateObserver&&) = delete;
    AppStateObserver& operator=(AppStateObserver&&) = delete;
    virtual ~AppStateObserver() = default;

    virtual void show(const AppState& state) = 0;
};

} // namespace gc::application
