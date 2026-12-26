// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "integration/phone_end_to_end/Browser.h"

#include "adapters/os/ChildProcess.h"

#include <catch2/catch_test_macros.hpp>
#include <httplib.h>

#include <chrono>
#include <cstdlib>
#include <format>
#include <fstream>
#include <stop_token>
#include <vector>

namespace gc::test {

namespace {

using namespace std::chrono_literals;

/// A JSON string.
std::string jsonText(std::string_view text)
{
    std::string json{'"'};
    for (const char letter : text) {
        switch (letter) {
        case '"': json += "\\\""; break;
        case '\\': json += "\\\\"; break;
        case '\n': json += "\\n"; break;
        case '\r': break;
        default: json += letter;
        }
    }
    return json += '"';
}

/// The text of the first string member called `name`; the protocol's answers here hold no escapes that matter.
std::string member(std::string_view json, std::string_view name)
{
    const auto label = std::format("\"{}\":", name);
    auto at = json.find(label);
    if (at == std::string_view::npos) {
        return {};
    }
    at = json.find('"', at + label.size());
    const auto end = at == std::string_view::npos ? at : json.find('"', at + 1);
    return end == std::string_view::npos ? std::string{} : std::string{json.substr(at + 1, end - at - 1)};
}

std::string environment(const char* name)
{
#ifdef _WIN32
    char* value = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&value, &size, name) != 0 || value == nullptr) {
        return {};
    }
    std::string text{value};
    std::free(value); // NOLINT: how _dupenv_s gives it
    return text;
#else
    const char* value = std::getenv(name);
    return value == nullptr ? std::string{} : std::string{value};
#endif
}

} // namespace

std::string Browser::find()
{
    if (auto chosen = environment("GC_TEST_BROWSER"); !chosen.empty()) {
        return chosen;
    }
    for (const auto* path : {"C:/Program Files/Google/Chrome/Application/chrome.exe",
             "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe", "/usr/bin/chromium",
             "/usr/bin/google-chrome"}) {
        if (std::filesystem::exists(path)) {
            return path;
        }
    }
    return {};
}

Browser::Browser(const std::filesystem::path& profile)
{
    const auto folder = profile.u8string();
    const std::vector<std::string> arguments{find(), "--headless=new", "--remote-debugging-port=0",
        std::format("--user-data-dir={}", std::string{folder.begin(), folder.end()}), "--no-first-run",
        "--no-default-browser-check", "--disable-background-networking", "--disable-component-update", "--disable-sync",
        "--disable-extensions", "--host-resolver-rules=MAP * ~NOTFOUND , EXCLUDE 127.0.0.1",
        "--ignore-certificate-errors", "--use-fake-device-for-media-stream", "--use-fake-ui-for-media-stream",
        "--autoplay-policy=no-user-gesture-required", "about:blank"};
    process_ = std::jthread{[arguments](const std::stop_token& stop) {
        (void)adapters::ChildProcess::run(arguments, [](std::string_view) {}, [&] { return stop.stop_requested(); });
    }};

    int port = 0;
    for (int wait = 0; wait < 200 && port == 0; ++wait) {
        std::this_thread::sleep_for(100ms);
        std::ifstream{profile / "DevToolsActivePort"} >> port;
    }
    REQUIRE(port != 0);
    httplib::Client pages{"127.0.0.1", port};
    std::string address;
    for (int wait = 0; wait < 50 && address.empty(); ++wait) {
        if (const auto list = pages.Get("/json/list"); list && list->body.contains("\"page\"")) {
            address = member(list->body, "webSocketDebuggerUrl");
        }
        std::this_thread::sleep_for(100ms);
    }
    REQUIRE_FALSE(address.empty());
    socket_ = std::make_unique<httplib::ws::WebSocketClient>(address);
    socket_->set_read_timeout(20s);
    REQUIRE(socket_->connect());
    command("Page.enable", "{}");
    command("Page.setBypassCSP", R"({"enabled":true})"); // the pretend camera brings its own worker
    command("Network.enable", "{}");
}

Browser::~Browser()
{
    if (socket_ && socket_->is_open()) {
        socket_->send(std::format(R"({{"id":{},"method":"Browser.close"}})", ++lastId_));
        std::this_thread::sleep_for(500ms); // it ends its own helpers; stopping it afterwards is for when it does not
    }
}

std::string Browser::command(std::string_view method, std::string_view parameters)
{
    const int id = ++lastId_;
    REQUIRE(socket_->send(std::format(R"({{"id":{},"method":"{}","params":{}}})", id, method, parameters)));
    const auto label = std::format("{{\"id\":{},", id);
    std::string answer;
    do { // events come in between
        answer.clear();
        REQUIRE(socket_->read(answer) == httplib::ws::ReadResult::Text);
    } while (!answer.starts_with(label));
    return answer;
}

void Browser::beforePages(std::string_view script)
{
    command("Page.addScriptToEvaluateOnNewDocument", std::format(R"({{"source":{}}})", jsonText(script)));
}

void Browser::open(std::string_view url)
{
    const auto answer = command("Page.navigate", std::format(R"({{"url":{}}})", jsonText(url)));
    REQUIRE_FALSE(answer.contains("errorText"));
}

std::string Browser::evaluate(std::string_view expression)
{
    return member(command("Runtime.evaluate",
                      std::format(R"({{"expression":{},"userGesture":true,"awaitPromise":true,"returnByValue":true}})",
                          jsonText(std::format("Promise.resolve({}).then(String)", expression)))),
        "value");
}

void Browser::cutNetwork(bool cut)
{
    command("Network.emulateNetworkConditions",
        std::format(R"({{"offline":{},"latency":0,"downloadThroughput":-1,"uploadThroughput":-1}})", cut));
}

} // namespace gc::test
