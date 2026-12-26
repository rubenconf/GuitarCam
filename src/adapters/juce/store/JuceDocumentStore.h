// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/session/ports/DocumentStore.h"

#include <juce_core/juce_core.h>

#include <string>
#include <string_view>

namespace gc::adapters {

/// `DocumentStore` as XML files `<name>.xml` in one folder. Saves write a temporary file and
/// rename it over the old one (JUCE `XmlElement::writeTo`), so a failed save leaves the previous file whole.
/// Backups are `<name>.xml.bak-<UTC time>` next to it.
class JuceDocumentStore final : public session::DocumentStore {
public:
    /// `directory` is created on the first save when it does not exist.
    explicit JuceDocumentStore(::juce::File directory);

    Expected<session::Document> load(std::string_view name) override;
    Expected<void> save(std::string_view name, const session::Document& document) override;
    Expected<std::string> moveAside(std::string_view name) override;

private:
    [[nodiscard]] ::juce::File fileFor(std::string_view name) const;

    ::juce::File directory_;
};

} // namespace gc::adapters
