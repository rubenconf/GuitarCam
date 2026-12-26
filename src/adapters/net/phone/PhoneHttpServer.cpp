// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/net/phone/PhoneHttpServer.h"

#include "adapters/net/phone/Certificate.h"
#include "adapters/net/phone/LocalAddress.h"
#include "adapters/net/phone/MbedTlsThreading.h"
#include "adapters/net/phone/PhoneMessages.h"

#include <PhonePage.h>
#include <httplib.h>
#include <psa/crypto.h>
#include <qrcodegen.hpp>

#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace gc::adapters {

namespace {

using httplib::Request;
using httplib::Response;

constexpr std::size_t largestBody = std::size_t{8} * 1024 * 1024;
/// A browser opens up to six connections, and a page that was just closed may still hold its own.
constexpr std::size_t serverThreads = 16;
/// The key travels once per connection; afterwards a connection is kept for as long as the page is open.
constexpr std::size_t requestsPerConnection = 10'000'000;
constexpr std::chrono::seconds networkTimeout{10};
/// How long the question for orders waits for a new one, less than what browsers and routers tolerate.
constexpr std::chrono::milliseconds orderWait{15'000};
constexpr std::size_t keyBytes = 16;

constexpr auto plainText = "text/plain";

constexpr int badRequest = 400;
constexpr int forbidden = 403;
constexpr int anotherPage = 409;

std::optional<std::string> newKey()
{
    std::array<std::uint8_t, keyBytes> bytes{};
    if (!startMbedTls() || psa_generate_random(bytes.data(), bytes.size()) != PSA_SUCCESS) {
        return std::nullopt;
    }
    std::string key;
    for (const auto byte : bytes) {
        key += std::format("{:02x}", byte);
    }
    return key;
}

/// Takes the same time wherever the difference is, so that the key cannot be guessed piece by piece.
bool sameKey(std::string_view given, std::string_view key)
{
    if (given.size() != key.size()) {
        return false;
    }
    unsigned difference = 0;
    for (std::size_t i = 0; i < key.size(); ++i) {
        difference |= static_cast<unsigned>(given.at(i)) ^ static_cast<unsigned>(key.at(i));
    }
    return difference == 0;
}

template <typename Number>
std::optional<Number> number(const Request& request, const char* name)
{
    const auto text = request.get_param_value(name);
    const char* const end = text.data() + text.size(); // NOLINT(cppcoreguidelines-pro-bounds-pointer-arithmetic)
    Number value{};
    const auto [stopped, error] = std::from_chars(text.data(), end, value);
    return error == std::errc{} && stopped == end ? std::optional{value} : std::nullopt;
}

std::string page(const Request& request)
{
    return request.get_param_value("p");
}

/// Answers a request of a page that may no longer be the camera.
void answer(Response& response, bool heard)
{
    response.status = heard ? httplib::StatusCode::OK_200 : anotherPage;
    response.set_content(heard ? "ok" : "replaced", plainText);
}

std::string_view toText(video::BatchAnswer stored)
{
    switch (stored) {
    case video::BatchAnswer::Stored: return "stored";
    case video::BatchAnswer::Full: return "full";
    case video::BatchAnswer::Unwanted: break;
    }
    return "unwanted";
}

video::QrCode toQrCode(const std::string& text)
{
    const auto code = qrcodegen::QrCode::encodeText(text.c_str(), qrcodegen::QrCode::Ecc::MEDIUM);
    video::QrCode squares{.size = static_cast<std::size_t>(code.getSize()), .dark = {}};
    for (int y = 0; y < code.getSize(); ++y) {
        for (int x = 0; x < code.getSize(); ++x) {
            squares.dark.push_back(code.getModule(x, y));
        }
    }
    return squares;
}

void hello(video::PhoneSession& session, const Request& request, Response& response)
{
    const auto width = number<std::uint32_t>(request, "width");
    const auto height = number<std::uint32_t>(request, "height");
    const auto fps = number<std::uint32_t>(request, "fps");
    constexpr std::uint32_t largestSide = 4'096;
    constexpr std::uint32_t mostFps = 1'000; // whatever a camera gives; only nonsense is refused
    if (page(request).empty() || !width || !height || !fps || *width < 16 || *height < 16 || *width > largestSide ||
        *height > largestSide || *fps == 0 || *fps > mostFps) {
        response.status = badRequest;
        return;
    }
    constexpr std::size_t longestName = 40;
    constexpr std::size_t longestCamera = 400;
    auto camera = request.get_param_value("camera").substr(0, longestCamera);
    std::erase_if(camera, [](char c) { return c < ' ' || c > '~'; }); // it goes into the log: one plain line
    session.introduce({.page = page(request),
        .name = request.get_param_value("name").substr(0, longestName),
        .width = *width,
        .height = *height,
        .fps = *fps,
        .h264 = request.get_param_value("h264") == "1",
        .camera = std::move(camera)});
    answer(response, true);
}

void time(video::PhoneSession& session, const Request& request, Response& response)
{
    std::optional<video::ClockExchange> previous;
    const auto sent = number<std::int64_t>(request, "sent");
    const auto host = number<std::int64_t>(request, "host");
    const auto received = number<std::int64_t>(request, "received");
    if (sent && host && received) {
        previous = {.sentUs = *sent, .hostNs = *host, .receivedUs = *received};
    }
    if (const auto now = session.time(page(request), previous)) {
        response.set_content(std::to_string(*now), plainText);
    } else {
        answer(response, false);
    }
}

void commands(video::PhoneSession& session, const Request& request, Response& response)
{
    const auto known = number<std::uint64_t>(request, "known").value_or(0);
    if (const auto order = session.order(page(request), known, orderWait)) {
        response.set_content(toJson(*order), "application/json");
    } else {
        answer(response, false);
    }
}

void preview(video::PhoneSession& session, const Request& request, Response& response)
{
    const auto bytes = std::as_bytes(std::span{request.body});
    answer(response, session.preview(page(request), {bytes.begin(), bytes.end()}));
}

void video(video::PhoneSession& session, const Request& request, Response& response)
{
    const auto take = number<std::uint64_t>(request, "take");
    const auto batch = number<std::uint64_t>(request, "batch");
    auto frames = parseFrames(request.body);
    if (!take || !batch || !frames) {
        response.status = badRequest;
        return;
    }
    const auto stored = session.video(page(request),
        {.take = *take,
            .number = *batch,
            .last = request.get_param_value("last") == "1",
            .frames = std::move(*frames)});
    response.set_content(std::string{toText(stored)}, plainText);
}

void status(video::PhoneSession& session, const Request& request, Response& response)
{
    answer(response,
        session.report(page(request),
            {.fps = number<double>(request, "fps").value_or(0.0),
                .waitingSeconds = number<double>(request, "waiting").value_or(0.0),
                .skippedFrames = number<std::uint64_t>(request, "skipped").value_or(0)}));
}

} // namespace

struct PhoneHttpServer::Running {
    Running(video::PhoneSession& served, const Certificate& certificate, std::string accessKey)
        : session(served)
        , key(std::move(accessKey))
        , authority(toDer(certificate.authorityPem))
        , server(httplib::SSLServer::PemMemory{.cert_pem = certificate.serverPem.c_str(),
              .cert_pem_len = certificate.serverPem.size(),
              .key_pem = certificate.keyPem.c_str(),
              .key_pem_len = certificate.keyPem.size(),
              .client_ca_pem = nullptr,
              .client_ca_pem_len = 0,
              .private_key_password = nullptr})
    {
        server.new_task_queue = [] { return new httplib::ThreadPool{serverThreads}; }; // NOLINT: httplib deletes it
        server.set_payload_max_length(largestBody);
#ifdef _WIN32
        // Windows would let another program open the same port and answer instead.
        server.set_socket_options(
            [](socket_t socket) { httplib::set_socket_opt(socket, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, 1); });
#endif
        server.set_keep_alive_max_count(requestsPerConnection);
        server.set_read_timeout(networkTimeout);
        server.set_write_timeout(networkTimeout);
        server.set_default_headers(
            {{"Cache-Control", "no-store"}, {"X-Content-Type-Options", "nosniff"}, {"Referrer-Policy", "no-referrer"},
                {"Content-Security-Policy",
                    "default-src 'none'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; connect-src 'self'; "
                    "media-src blob: mediastream:; base-uri 'none'; form-action 'none'; frame-ancestors 'none'"}});
        server.set_pre_routing_handler([this](const Request& request, Response& response) {
            if (isPrivateAddress(request.remote_addr) && sameKey(request.get_param_value("k"), key)) {
                return httplib::Server::HandlerResponse::Unhandled;
            }
            response.status = forbidden;
            response.set_content("Scan the code that GuitarCam shows now.", plainText);
            return httplib::Server::HandlerResponse::Handled;
        });
        server.Get("/", [](const Request&, Response& response) {
            response.set_content(std::string{phonePage}, "text/html; charset=utf-8");
        });
        server.Get("/certificate", [this](const Request&, Response& response) {
            // Inline: an iPhone offers to install it, instead of putting it among the downloads.
            response.set_header("Content-Disposition", "inline; filename=\"GuitarCam.crt\"");
            response.set_content(authority, "application/x-x509-ca-cert");
        });
        const auto serve = [this](auto handler) {
            return [this, handler](const Request& request, Response& response) { handler(session, request, response); };
        };
        server.Post("/api/hello", serve(hello));
        server.Get("/api/time", serve(time));
        server.Get("/api/commands", serve(commands));
        server.Post("/api/preview", serve(preview));
        server.Post("/api/video", serve(video));
        server.Post("/api/status", serve(status));
    }

    video::PhoneSession& session;
    std::string key;
    std::string authority;
    httplib::SSLServer server;
    std::jthread thread;
};

PhoneHttpServer::PhoneHttpServer(Options options)
    : options_(std::move(options))
{}

PhoneHttpServer::~PhoneHttpServer()
{
    stop();
}

Expected<video::PhoneAddress> PhoneHttpServer::start(video::PhoneSession& session)
{
    stop();
    const auto address = options_.address ? options_.address : localAddress();
    if (!address) {
        return std::unexpected(
            Error{.code = ErrorCode::FailedPrecondition, .message = "This PC is in no network", .context = {}});
    }
    auto certificate = loadOrMakeCertificate(options_.certificateFolder, *address,
        std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
    if (!certificate) {
        return std::unexpected(std::move(certificate.error()));
    }
    const auto key = newKey();
    if (!key) {
        return std::unexpected(
            Error{.code = ErrorCode::Internal, .message = "The encryption library does not start", .context = {}});
    }
    auto running = std::make_unique<Running>(session, *certificate, *key);
    int port = options_.port;
    if (!running->server.is_valid()) {
        port = -1;
    } else if (port == 0 || !running->server.bind_to_port(*address, port)) {
        running->server.stop(); // after a failure it refuses everything until told to start over
        port = running->server.bind_to_any_port(*address);
    }
    if (port < 0) {
        return std::unexpected(Error{.code = ErrorCode::Unavailable,
            .message = "The phone page cannot be opened on the network",
            .context = {}});
    }
    running->thread = std::jthread{[server = &running->server] { server->listen_after_bind(); }};
    running->server.wait_until_ready();
    running_ = std::move(running);
    const auto url = std::format("https://{}:{}/?k={}", *address, port, *key);
    return video::PhoneAddress{.url = url, .code = toQrCode(url)};
}

void PhoneHttpServer::stop()
{
    if (running_) {
        running_->server.stop();
        running_.reset(); // waits for the thread
    }
}

} // namespace gc::adapters
