// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// A small program for the ChildProcess tests, so they behave the same on every OS:
//   args <a> <b> …    prints each argument on its own stdout line (UTF-8), "to stderr" on stderr, exits with 3
//   flood             writes 200 KiB to stderr between two stdout lines, exits with 0
//   wait              prints "waiting" and sleeps for 60 s
//   priority          prints "low" once its priority is lowered (within a second), else "normal"

#include <chrono>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/resource.h>
#endif

namespace {

bool lowered()
{
#ifdef _WIN32
    return GetPriorityClass(GetCurrentProcess()) == IDLE_PRIORITY_CLASS;
#else
    return getpriority(PRIO_PROCESS, 0) > 0;
#endif
}

int run(const std::vector<std::string>& arguments)
{
    const std::string_view mode = arguments.size() > 1 ? std::string_view{arguments[1]} : std::string_view{};
    if (mode == "args") {
        for (std::size_t i = 2; i < arguments.size(); ++i) {
            std::fputs(arguments[i].c_str(), stdout);
            std::fputs("\n", stdout);
        }
        std::fputs("to stderr\n", stderr);
        return 3;
    }
    if (mode == "flood") {
        std::puts("first");
        std::fflush(stdout);
        const std::string block(1'024, 'e');
        for (int i = 0; i < 200; ++i) {
            std::fputs(block.c_str(), stderr);
        }
        std::fputs("\nlast error line", stderr);
        std::puts("second");
        return 0;
    }
    if (mode == "priority") {
        // The parent lowers it just after it starts.
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds{1};
        while (!lowered() && std::chrono::steady_clock::now() < until) {
            std::this_thread::sleep_for(std::chrono::milliseconds{10});
        }
        std::puts(lowered() ? "low" : "normal");
        return 0;
    }
    if (mode == "wait") {
        std::puts("waiting");
        std::fflush(stdout);
        std::this_thread::sleep_for(std::chrono::seconds{60});
        return 0;
    }
    return 2;
}

} // namespace

#ifdef _WIN32
// The arguments as UTF-8, whatever the system code page.
int wmain(int argc, wchar_t** argv)
{
    std::vector<std::string> arguments;
    for (int i = 0; i < argc; ++i) {
        const int size = WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, nullptr, 0, nullptr, nullptr);
        std::string utf8(static_cast<std::size_t>(size), '\0');
        WideCharToMultiByte(CP_UTF8, 0, argv[i], -1, utf8.data(), size, nullptr, nullptr);
        utf8.pop_back(); // the terminating zero
        arguments.push_back(std::move(utf8));
    }
    return run(arguments);
}
#else
int main(int argc, char** argv)
{
    const std::span all{argv, static_cast<std::size_t>(argc)};
    return run(std::vector<std::string>(all.begin(), all.end()));
}
#endif
