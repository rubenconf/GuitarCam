// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <thread>

namespace httplib::ws {
class WebSocketClient;
}

namespace gc::test {

/// The Chrome or Edge of this PC without a window, with an empty profile and no way out to the internet, steered
/// through its debugging protocol. It stands for the phone's browser.
class Browser {
public:
    /// `profile` is an empty folder it may fill.
    explicit Browser(const std::filesystem::path& profile);
    Browser(const Browser&) = delete;
    Browser& operator=(const Browser&) = delete;
    Browser(Browser&&) = delete;
    Browser& operator=(Browser&&) = delete;
    ~Browser();

    /// The browser to use: `GC_TEST_BROWSER`, or one in its usual place; empty without any.
    [[nodiscard]] static std::string find();

    /// Runs `script` before anything of the pages opened from now on.
    void beforePages(std::string_view script);
    void open(std::string_view url);
    /// The value of a JavaScript expression, or of what it promises, as text.
    std::string evaluate(std::string_view expression);
    /// Cuts the page off from every network, this PC included, or connects it again.
    void cutNetwork(bool cut);

private:
    std::string command(std::string_view method, std::string_view parameters);

    std::jthread process_;
    std::unique_ptr<httplib::ws::WebSocketClient> socket_;
    int lastId_{0};
};

} // namespace gc::test
