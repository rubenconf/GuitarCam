// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/net/phone/Certificate.h"

#include "support/TemporaryDirectory.h"

#include <catch2/catch_test_macros.hpp>
#include <httplib.h>

#include <chrono>
#include <string>
#include <thread>

using namespace gc;
using namespace gc::adapters;
using namespace std::chrono_literals;

namespace {

constexpr auto localAddress = "127.0.0.1";

std::chrono::sys_seconds now()
{
    return std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
}

/// A server with this certificate, on a free port of this PC only.
class SecureServer {
public:
    explicit SecureServer(const Certificate& certificate)
        : server_(httplib::SSLServer::PemMemory{.cert_pem = certificate.serverPem.c_str(),
              .cert_pem_len = certificate.serverPem.size(),
              .key_pem = certificate.keyPem.c_str(),
              .key_pem_len = certificate.keyPem.size(),
              .client_ca_pem = nullptr,
              .client_ca_pem_len = 0,
              .private_key_password = nullptr})
    {
        server_.Get(
            "/", [](const httplib::Request&, httplib::Response& answer) { answer.set_content("hello", "text/plain"); });
        port_ = server_.bind_to_any_port(localAddress);
        thread_ = std::jthread{[this] { server_.listen_after_bind(); }};
        server_.wait_until_ready();
    }
    ~SecureServer() { server_.stop(); }
    SecureServer(const SecureServer&) = delete;
    SecureServer& operator=(const SecureServer&) = delete;
    SecureServer(SecureServer&&) = delete;
    SecureServer& operator=(SecureServer&&) = delete;

    /// What a browser that trusts only this authority gets.
    [[nodiscard]] std::string ask(const std::string& authorityPem) const
    {
        httplib::SSLClient client{localAddress, port_};
        client.load_ca_cert_store(authorityPem.c_str(), authorityPem.size());
        const auto answer = client.Get("/");
        return answer ? answer->body : httplib::to_string(answer.error());
    }

private:
    httplib::SSLServer server_;
    int port_{0};
    std::jthread thread_;
};

} // namespace

TEST_CASE(
    "A page served with a fresh certificate opens for a client that trusts its authority", "[net][phone][learning]")
{
    const auto certificate = makeCertificate(localAddress, now());
    REQUIRE(certificate);
    const SecureServer server{*certificate};

    CHECK(server.ask(certificate->authorityPem) == "hello");
}

TEST_CASE("Another PC's authority does not open the page", "[net][phone]")
{
    const auto certificate = makeCertificate(localAddress, now());
    const auto stranger = makeCertificate(localAddress, now());
    REQUIRE((certificate && stranger));
    const SecureServer server{*certificate};

    CHECK(server.ask(stranger->authorityPem) != "hello");
}

TEST_CASE("A certificate for another address does not open the page", "[net][phone]")
{
    const auto certificate = makeCertificate("192.168.1.20", now());
    REQUIRE(certificate);
    const SecureServer server{*certificate};

    CHECK(server.ask(certificate->authorityPem) != "hello");
}

TEST_CASE("The certificate is good for every address the router may give this PC", "[net][phone]")
{
    const auto certificate = makeCertificate("127.0.0.77", now());
    REQUIRE(certificate);
    const SecureServer server{*certificate};

    CHECK(server.ask(certificate->authorityPem) == "hello");
}

TEST_CASE("The certificate needs an IPv4 address", "[net][phone]")
{
    CHECK(makeCertificate("not an address", now()).error().code == ErrorCode::InvalidArgument);
}

TEST_CASE("The certificate is kept, and replaced only when it stops being good", "[net][phone]")
{
    const test::TemporaryDirectory folder;
    const auto first = loadOrMakeCertificate(folder.path(), localAddress, now());
    REQUIRE(first);

    CHECK(loadOrMakeCertificate(folder.path(), localAddress, now())->serverPem == first->serverPem);

    SECTION("the router gives the PC another address")
    {
        CHECK(loadOrMakeCertificate(folder.path(), "127.0.0.200", now())->serverPem == first->serverPem);
    }
    SECTION("the PC is in another network")
    {
        CHECK(loadOrMakeCertificate(folder.path(), "192.168.1.20", now())->serverPem != first->serverPem);
    }
    SECTION("it is about to end")
    {
        CHECK(loadOrMakeCertificate(folder.path(), localAddress, now() + std::chrono::days{795})->serverPem !=
            first->serverPem);
    }
    SECTION("a file is damaged")
    {
        std::filesystem::resize_file(folder.path() / "server-key.pem", 20);
        CHECK(loadOrMakeCertificate(folder.path(), localAddress, now())->serverPem != first->serverPem);
    }
}
