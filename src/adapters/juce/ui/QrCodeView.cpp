// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/juce/ui/QrCodeView.h"

#include <algorithm>
#include <cstddef>

namespace gc::adapters {

namespace {

constexpr int quietSquares = 4; // on each side, as the QR standard asks

} // namespace

QrCodeView::QrCodeView()
{
    setComponentID("phoneCode");
    setTitle(TRANS("Code to open the camera page on your phone"));
    setInterceptsMouseClicks(false, false);
}

void QrCodeView::show(const video::QrCode& code)
{
    if (code.size != code_.size || code.dark != code_.dark) {
        code_ = code;
        repaint();
    }
}

void QrCodeView::paint(::juce::Graphics& g)
{
    const auto squares = static_cast<int>(code_.size);
    const int wide = squares + (2 * quietSquares);
    const int square = std::min(getWidth(), getHeight()) / wide;
    if (squares == 0 || square == 0) {
        return;
    }
    const auto paper = getLocalBounds().withSizeKeepingCentre(wide * square, wide * square);
    g.setColour(::juce::Colours::white); // readers need dark on light, whatever the theme
    g.fillRect(paper);
    g.setColour(::juce::Colours::black);
    for (int row = 0; row < squares; ++row) {
        for (int column = 0; column < squares; ++column) {
            if (code_.dark[(static_cast<std::size_t>(row) * code_.size) + static_cast<std::size_t>(column)]) {
                g.fillRect(paper.getX() + ((column + quietSquares) * square),
                    paper.getY() + ((row + quietSquares) * square), square, square);
            }
        }
    }
}

} // namespace gc::adapters
