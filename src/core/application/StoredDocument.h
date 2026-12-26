// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"
#include "core/base/Log.h"
#include "core/session/Document.h"
#include "core/session/LoadPolicy.h"
#include "core/session/ports/DocumentStore.h"

#include <string>
#include <string_view>
#include <utility>

namespace gc::application {

/// One stored document (settings, session) held in memory: loaded once with the `LoadPolicy`, changed with
/// `update`, written with `save` when it changed. Main thread only.
template <typename T>
class StoredDocument {
public:
    using FromDocument = Expected<T> (*)(const session::Document&);
    using ToDocument = session::Document (*)(const T&);

    StoredDocument(session::DocumentStore& store, Log& log, std::string_view name, FromDocument fromDocument,
        ToDocument toDocument)
        : store_(store)
        , log_(log)
        , name_(name)
        , toDocument_(toDocument)
        , loaded_(session::loadOrDefaults<T>(store, name, fromDocument))
    {
        if (loaded_.problem) {
            log_.warn("Stored {} reset to defaults ({}: {}); old file kept as '{}'", name_,
                toString(loaded_.problem->code), loaded_.problem->message, loaded_.backupName);
        }
    }

    [[nodiscard]] const T& value() const noexcept { return loaded_.value; }
    [[nodiscard]] const session::Loaded<T>& loadResult() const noexcept { return loaded_; }
    [[nodiscard]] bool unsaved() const noexcept { return unsaved_; }

    /// Applies `change` to the value; it is saved by the next `save` if it differs.
    template <typename Change>
    void update(Change&& change)
    {
        T changed = loaded_.value;
        std::forward<Change>(change)(changed);
        if (!(changed == loaded_.value)) {
            loaded_.value = std::move(changed);
            unsaved_ = true;
        }
    }

    /// Writes the value if it changed since the last save; a failure is logged and retried on the next save.
    void save()
    {
        if (!unsaved_) {
            return;
        }
        if (auto saved = store_.save(name_, toDocument_(loaded_.value)); !saved) {
            log_.error("Could not save {} ({}: {}, {})", name_, toString(saved.error().code), saved.error().message,
                saved.error().context);
            return;
        }
        unsaved_ = false;
    }

private:
    session::DocumentStore& store_;
    Log& log_;
    std::string name_;
    ToDocument toDocument_;
    session::Loaded<T> loaded_;
    bool unsaved_{false};
};

} // namespace gc::application
