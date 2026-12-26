// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/video/ports/PhoneServer.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace gc::adapters {

/// A QR code as large as its bounds allow, in whole pixels per square and with the white border readers need.
class QrCodeView final : public ::juce::Component {
public:
    QrCodeView();

    void show(const video::QrCode& code);

    void paint(::juce::Graphics& g) override;

private:
    video::QrCode code_;
};

} // namespace gc::adapters
