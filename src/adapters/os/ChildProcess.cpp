// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/os/ChildProcess.h"

#include <reproc/reproc.h>

#include <array>
#include <cstdint>
#include <memory>
#include <system_error>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/resource.h>
#endif

namespace gc::adapters {

namespace {

/// How often the cancel check is asked while the program is quiet.
constexpr int pollMilliseconds = 100;
/// After a cancel: time to exit after a polite request, then after a forced one.
constexpr int terminateMilliseconds = 2'000;
constexpr int killMilliseconds = 2'000;

struct ProcessDeleter {
    void operator()(reproc_t* process) const noexcept { reproc_destroy(process); }
};
using ProcessHandle = std::unique_ptr<reproc_t, ProcessDeleter>;

Error processError(int code, std::string_view what, const std::string& program)
{
    // reproc returns negated system error codes.
    const auto condition = std::system_category().default_error_condition(-code);
    ErrorCode mapped = ErrorCode::Unavailable;
    if (condition == std::errc::no_such_file_or_directory) {
        mapped = ErrorCode::NotFound;
    } else if (condition == std::errc::permission_denied) {
        mapped = ErrorCode::PermissionDenied;
    }
    return Error{.code = mapped, .message = std::string{what} + ": " + reproc_strerror(code), .context = program};
}

/// Splits a stream into lines as bytes arrive.
class LineSplitter {
public:
    void feed(std::string_view bytes, const ChildProcess::LineHandler& onLine)
    {
        pending_.append(bytes);
        std::size_t start = 0;
        for (auto end = pending_.find('\n'); end != std::string::npos; end = pending_.find('\n', start)) {
            auto line = std::string_view{pending_}.substr(start, end - start);
            if (line.ends_with('\r')) {
                line.remove_suffix(1);
            }
            onLine(line);
            start = end + 1;
        }
        pending_.erase(0, start);
    }

    void finish(const ChildProcess::LineHandler& onLine)
    {
        if (!pending_.empty()) {
            onLine(pending_);
            pending_.clear();
        }
    }

private:
    std::string pending_;
};

/// Best effort: a program left at normal priority still does its work, only less politely.
void lower(reproc_t* process)
{
    const int pid = reproc_pid(process);
    if (pid <= 0) {
        return;
    }
#ifdef _WIN32
    if (HANDLE handle = OpenProcess(PROCESS_SET_INFORMATION, FALSE, static_cast<DWORD>(pid)); handle != nullptr) {
        SetPriorityClass(handle, IDLE_PRIORITY_CLASS);
        CloseHandle(handle);
    }
#else
    constexpr int lowest = 19; // the nicest a process can be
    setpriority(PRIO_PROCESS, static_cast<id_t>(pid), lowest);
#endif
}

void keepTail(std::string& tail, std::string_view bytes)
{
    tail.append(bytes);
    if (tail.size() > ChildProcess::errorTailBytes) {
        tail.erase(0, tail.size() - ChildProcess::errorTailBytes);
    }
}

} // namespace

Expected<ProcessOutcome> ChildProcess::run(std::span<const std::string> arguments, const LineHandler& onOutputLine,
    const CancelCheck& cancelled, ProcessPriority priority)
{
    if (arguments.empty()) {
        return std::unexpected(
            Error{.code = ErrorCode::InvalidArgument, .message = "No program to run", .context = {}});
    }
    const std::string& program = arguments.front();
    std::vector<const char*> argv;
    argv.reserve(arguments.size() + 1);
    for (const auto& argument : arguments) {
        argv.push_back(argument.c_str());
    }
    argv.push_back(nullptr);

    ProcessHandle process{reproc_new()};
    if (!process) {
        return std::unexpected(
            Error{.code = ErrorCode::ResourceExhausted, .message = "Out of memory", .context = program});
    }
    reproc_options options{};
    options.redirect.in.type = REPROC_REDIRECT_DISCARD;
    options.redirect.out.type = REPROC_REDIRECT_PIPE;
    options.redirect.err.type = REPROC_REDIRECT_PIPE; // reproc's default for stderr is the parent's
    options.nonblocking = true;
    // When this process ends first, the child is stopped as after a cancel.
    options.stop = {.first = {.action = REPROC_STOP_TERMINATE, .timeout = terminateMilliseconds},
        .second = {.action = REPROC_STOP_KILL, .timeout = killMilliseconds},
        .third = {}};
    if (const int started = reproc_start(process.get(), argv.data(), options); started < 0) {
        return std::unexpected(processError(started, "Could not start the program", program));
    }
    if (priority == ProcessPriority::Low) {
        lower(process.get());
    }

    ProcessOutcome outcome;
    LineSplitter lines;
    std::array<std::uint8_t, 4'096> buffer{};
    bool outputOpen = true;
    bool errorOpen = true;
    while (outputOpen || errorOpen) {
        if (cancelled && cancelled()) {
            reproc_stop(process.get(), options.stop);
            return std::unexpected(Error{.code = ErrorCode::Cancelled, .message = "Stopped", .context = program});
        }
        reproc_event_source source{.process = process.get(),
            .interests = (outputOpen ? REPROC_EVENT_OUT : 0) | (errorOpen ? REPROC_EVENT_ERR : 0),
            .events = 0};
        const int polled = reproc_poll(&source, 1, pollMilliseconds);
        if (polled == REPROC_EPIPE) {
            break;
        }
        if (polled < 0) {
            reproc_stop(process.get(), options.stop);
            return std::unexpected(processError(polled, "Could not read the program's output", program));
        }
        // Reads what one stream has ready; false once the program closed it.
        const auto readFrom = [&](REPROC_STREAM stream) {
            const int read = reproc_read(process.get(), stream, buffer.data(), buffer.size());
            if (read == REPROC_EPIPE) {
                return false;
            }
            if (read > 0) { // otherwise REPROC_EWOULDBLOCK: nothing after all
                // reproc reads bytes as uint8_t; they are text.
                // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
                const auto* const text = reinterpret_cast<const char*>(buffer.data());
                const std::string_view bytes{text, static_cast<std::size_t>(read)};
                if (stream == REPROC_STREAM_OUT) {
                    lines.feed(bytes, onOutputLine);
                } else {
                    keepTail(outcome.errorTail, bytes);
                }
            }
            return true;
        };
        if ((source.events & REPROC_EVENT_OUT) != 0) {
            outputOpen = readFrom(REPROC_STREAM_OUT);
        }
        if ((source.events & REPROC_EVENT_ERR) != 0) {
            errorOpen = readFrom(REPROC_STREAM_ERR);
        }
    }
    lines.finish(onOutputLine);

    const int status = reproc_wait(process.get(), REPROC_INFINITE);
    if (status < 0) {
        return std::unexpected(processError(status, "Could not wait for the program", program));
    }
    outcome.exitCode = status;
    return outcome;
}

std::string locateFfmpeg(const std::filesystem::path& appFolder)
{
#ifdef _WIN32
    constexpr std::string_view name = "ffmpeg.exe";
#else
    constexpr std::string_view name = "ffmpeg";
#endif
    std::error_code error;
    if (const auto shipped = appFolder / name; std::filesystem::is_regular_file(shipped, error)) {
        const auto utf8 = shipped.u8string();
        return {utf8.begin(), utf8.end()};
    }
    return std::string{name};
}

} // namespace gc::adapters
