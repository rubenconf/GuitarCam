// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#include "adapters/net/phone/Certificate.h"

#include "adapters/net/phone/MbedTlsThreading.h"

#include <mbedtls/asn1.h>
#include <mbedtls/ecp.h>
#include <mbedtls/entropy.h>
#include <mbedtls/error.h>
#include <mbedtls/oid.h>
#include <mbedtls/pk.h>
#include <mbedtls/x509_crt.h>
#include <psa/crypto.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <iterator>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>

namespace gc::adapters {

namespace {

/// Apple refuses server certificates that last longer than 825 days. The shorter limits of browsers are only for the
/// authorities they come with, not for one the player installs.
constexpr std::chrono::days lifetime{800};
/// A kept certificate is replaced when it has less than this left, so it never ends in the middle of a session.
constexpr std::chrono::days renewal{7};
/// Phones whose clock is a little behind must not find a certificate "from the future".
constexpr std::chrono::days clockMargin{1};

constexpr auto authorityName = "CN=GuitarCam on this PC,O=GuitarCam";
constexpr auto serverName = "CN=GuitarCam camera page,O=GuitarCam";
constexpr std::size_t pemCapacity = 8192;
/// The addresses a home router hands out differ in the last number, from 1 to this.
constexpr std::uint8_t lastNeighbour = 254;
constexpr std::size_t serialBytes = 16;

constexpr auto authorityFile = "authority.pem";
constexpr auto serverFile = "server.pem";
constexpr auto keyFile = "server-key.pem";

struct Key {
    Key() { mbedtls_pk_init(&context); }
    ~Key() { mbedtls_pk_free(&context); }
    Key(const Key&) = delete;
    Key& operator=(const Key&) = delete;
    Key(Key&&) = delete;
    Key& operator=(Key&&) = delete;

    mbedtls_pk_context context{};
};

struct Parsed {
    Parsed() { mbedtls_x509_crt_init(&certificate); }
    ~Parsed() { mbedtls_x509_crt_free(&certificate); }
    Parsed(const Parsed&) = delete;
    Parsed& operator=(const Parsed&) = delete;
    Parsed(Parsed&&) = delete;
    Parsed& operator=(Parsed&&) = delete;

    mbedtls_x509_crt certificate{};
};

struct Writer {
    Writer() { mbedtls_x509write_crt_init(&context); }
    ~Writer() { mbedtls_x509write_crt_free(&context); }
    Writer(const Writer&) = delete;
    Writer& operator=(const Writer&) = delete;
    Writer(Writer&&) = delete;
    Writer& operator=(Writer&&) = delete;

    mbedtls_x509write_cert context{};
};

/// Runs Mbed TLS calls until one fails.
class Steps {
public:
    Steps& then(int result)
    {
        if (result_ == 0 && result < 0) {
            result_ = result;
        }
        return *this;
    }
    [[nodiscard]] Expected<void> result() const
    {
        if (result_ == 0) {
            return {};
        }
        std::array<char, 128> text{};
        mbedtls_strerror(result_, text.data(), text.size());
        return std::unexpected(Error{.code = ErrorCode::Internal,
            .message = std::format("Cannot make the certificate of the phone page: {}", text.data()),
            .context = {}});
    }

private:
    int result_{0};
};

/// The source of random numbers Mbed TLS asks for in its calls.
int randomBytes(void* /*state*/, unsigned char* target, std::size_t size)
{
    return psa_generate_random(target, size) == PSA_SUCCESS ? 0 : MBEDTLS_ERR_ENTROPY_SOURCE_FAILED;
}

int makeKey(Key& key)
{
    const int prepared = mbedtls_pk_setup(&key.context, mbedtls_pk_info_from_type(MBEDTLS_PK_ECKEY));
    return prepared != 0
        ? prepared
        : mbedtls_ecp_gen_key(MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec(key.context), randomBytes, nullptr);
}

std::string asn1Time(std::chrono::sys_seconds time)
{
    return std::format("{:%Y%m%d%H%M%S}", time);
}

/// What both certificates have in common.
void prepare(Steps& steps, Writer& writer, std::chrono::sys_seconds now)
{
    std::array<unsigned char, serialBytes> serial{};
    steps.then(randomBytes(nullptr, serial.data(), serial.size()));
    serial.front() = static_cast<unsigned char>((serial.front() & 0x3FU) | 0x40U); // positive, and not zero
    mbedtls_x509write_crt_set_version(&writer.context, MBEDTLS_X509_CRT_VERSION_3);
    mbedtls_x509write_crt_set_md_alg(&writer.context, MBEDTLS_MD_SHA256);
    steps.then(mbedtls_x509write_crt_set_serial_raw(&writer.context, serial.data(), serial.size()))
        .then(mbedtls_x509write_crt_set_validity(
            &writer.context, asn1Time(now - clockMargin).c_str(), asn1Time(now + lifetime).c_str()))
        .then(mbedtls_x509write_crt_set_issuer_name(&writer.context, authorityName));
}

std::string toPem(Steps& steps, Writer& writer)
{
    std::array<unsigned char, pemCapacity> pem{};
    steps.then(mbedtls_x509write_crt_pem(&writer.context, pem.data(), pem.size(), randomBytes, nullptr));
    return {pem.begin(), std::ranges::find(pem, static_cast<unsigned char>(0))};
}

/// Mbed TLS reads PEM text with its final zero included.
std::pair<const unsigned char*, std::size_t> pemBytes(const std::string& pem)
{
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): Mbed TLS reads text as unsigned char
    return {reinterpret_cast<const unsigned char*>(pem.c_str()), pem.size() + 1};
}

int parse(Parsed& target, const std::string& pem)
{
    const auto [bytes, size] = pemBytes(pem);
    return mbedtls_x509_crt_parse(&target.certificate, bytes, size);
}

std::chrono::sys_seconds toTime(const mbedtls_x509_time& time)
{
    using namespace std::chrono;
    const year_month_day date{
        year{time.year}, month{static_cast<unsigned>(time.mon)}, day{static_cast<unsigned>(time.day)}};
    return sys_days{date} + hours{time.hour} + minutes{time.min} + seconds{time.sec};
}

/// The address that differs from this one only in the last number.
std::string neighbour(const std::string& address, std::uint8_t last)
{
    return std::format("{}.{}", address.substr(0, address.rfind('.')), last);
}

/// The three parts belong together, are for this address and those around it, and last long enough.
bool stillGood(const Certificate& kept, const std::string& address, std::chrono::sys_seconds now)
{
    Parsed authority;
    Parsed server;
    Key key;
    const auto [keyBytes, keySize] = pemBytes(kept.keyPem);
    if (parse(authority, kept.authorityPem) != 0 || parse(server, kept.serverPem) != 0 ||
        mbedtls_pk_parse_key(&key.context, keyBytes, keySize, nullptr, 0, randomBytes, nullptr) != 0 ||
        mbedtls_pk_check_pair(&server.certificate.pk, &key.context, randomBytes, nullptr) != 0) {
        return false;
    }
    const auto isFor = [&](const std::string& name) {
        std::uint32_t flags = 0;
        return mbedtls_x509_crt_verify(
                   &server.certificate, &authority.certificate, nullptr, name.c_str(), &flags, nullptr, nullptr) == 0;
    };
    return isFor(address) && isFor(neighbour(address, 1)) && isFor(neighbour(address, lastNeighbour)) &&
        toTime(server.certificate.valid_to) > now + renewal;
}

std::string readFile(const std::filesystem::path& file)
{
    std::ifstream stream{file, std::ios::binary};
    return {std::istreambuf_iterator<char>{stream}, {}};
}

bool writeFile(const std::filesystem::path& file, const std::string& text)
{
    std::ofstream stream{file, std::ios::binary | std::ios::trunc};
    stream << text;
    stream.close();
    return !stream.fail();
}

} // namespace

Expected<Certificate> makeCertificate(const std::string& address, std::chrono::sys_seconds now)
{
    std::array<unsigned char, 4> ip{};
    if (mbedtls_x509_crt_parse_cn_inet_pton(address.c_str(), ip.data()) != ip.size()) {
        return std::unexpected(
            Error{.code = ErrorCode::InvalidArgument, .message = "Not an IPv4 address", .context = address});
    }
    if (!startMbedTls()) {
        return std::unexpected(
            Error{.code = ErrorCode::Internal, .message = "The encryption library does not start", .context = {}});
    }

    Steps steps;
    Key authorityKey;
    Key serverKey;
    steps.then(makeKey(authorityKey)).then(makeKey(serverKey));
    if (auto ready = steps.result(); !ready) {
        return std::unexpected(std::move(ready.error()));
    }

    Writer authority;
    prepare(steps, authority, now);
    mbedtls_x509write_crt_set_subject_key(&authority.context, &authorityKey.context);
    mbedtls_x509write_crt_set_issuer_key(&authority.context, &authorityKey.context);
    steps.then(mbedtls_x509write_crt_set_subject_name(&authority.context, authorityName))
        .then(mbedtls_x509write_crt_set_basic_constraints(&authority.context, 1, 0))
        .then(mbedtls_x509write_crt_set_key_usage(&authority.context, MBEDTLS_X509_KU_KEY_CERT_SIGN))
        .then(mbedtls_x509write_crt_set_subject_key_identifier(&authority.context));

    Writer server;
    prepare(steps, server, now);
    mbedtls_x509write_crt_set_subject_key(&server.context, &serverKey.context);
    mbedtls_x509write_crt_set_issuer_key(&server.context, &authorityKey.context);
    // For every address the router may give this PC: a phone that trusts it is not asked again when that changes.
    std::array<std::array<unsigned char, 4>, lastNeighbour> addresses{};
    std::array<mbedtls_x509_san_list, lastNeighbour> names{};
    for (std::size_t i = 0; i < names.size(); ++i) {
        auto& one = addresses.at(i);
        one = ip;
        one.back() = static_cast<unsigned char>(i + 1);
        auto& entry = names.at(i);
        entry.node.type = MBEDTLS_X509_SAN_IP_ADDRESS;
        auto& name = entry.node.san.unstructured_name; // NOLINT(cppcoreguidelines-pro-type-union-access): a C interface
        name.p = one.data();
        name.len = one.size();
        entry.next = i + 1 < names.size() ? &names.at(i + 1) : nullptr;
    }
    std::string serverAuth{MBEDTLS_OID_SERVER_AUTH, sizeof(MBEDTLS_OID_SERVER_AUTH) - 1};
    mbedtls_asn1_sequence usage{};
    usage.buf.tag = MBEDTLS_ASN1_OID;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast): Mbed TLS reads identifiers as unsigned char
    usage.buf.p = reinterpret_cast<unsigned char*>(serverAuth.data());
    usage.buf.len = serverAuth.size();
    steps.then(mbedtls_x509write_crt_set_subject_name(&server.context, serverName))
        .then(mbedtls_x509write_crt_set_basic_constraints(&server.context, 0, -1))
        .then(mbedtls_x509write_crt_set_key_usage(&server.context, MBEDTLS_X509_KU_DIGITAL_SIGNATURE))
        .then(mbedtls_x509write_crt_set_ext_key_usage(&server.context, &usage))
        .then(mbedtls_x509write_crt_set_subject_alternative_name(&server.context, names.data()))
        .then(mbedtls_x509write_crt_set_subject_key_identifier(&server.context))
        .then(mbedtls_x509write_crt_set_authority_key_identifier(&server.context));

    Certificate made{.authorityPem = toPem(steps, authority), .serverPem = toPem(steps, server), .keyPem = {}};
    std::array<unsigned char, pemCapacity> key{};
    steps.then(mbedtls_pk_write_key_pem(&serverKey.context, key.data(), key.size()));
    made.keyPem.assign(key.begin(), std::ranges::find(key, static_cast<unsigned char>(0)));
    return steps.result().transform([&made] { return std::move(made); });
}

Expected<Certificate> loadOrMakeCertificate(
    const std::filesystem::path& folder, const std::string& address, std::chrono::sys_seconds now)
{
    if (!startMbedTls()) {
        return std::unexpected(
            Error{.code = ErrorCode::Internal, .message = "The encryption library does not start", .context = {}});
    }
    Certificate kept{.authorityPem = readFile(folder / authorityFile),
        .serverPem = readFile(folder / serverFile),
        .keyPem = readFile(folder / keyFile)};
    if (stillGood(kept, address, now)) {
        return kept;
    }
    auto made = makeCertificate(address, now);
    if (made) {
        // One that cannot be kept still works: the phone only asks again the next time.
        std::error_code ignored;
        std::filesystem::create_directories(folder, ignored);
        static_cast<void>(writeFile(folder / authorityFile, made->authorityPem) &&
            writeFile(folder / serverFile, made->serverPem) && writeFile(folder / keyFile, made->keyPem));
    }
    return made;
}

std::string toDer(const std::string& pem)
{
    Parsed certificate;
    if (parse(certificate, pem) != 0) {
        return {};
    }
    const std::span raw{certificate.certificate.raw.p, certificate.certificate.raw.len};
    return {raw.begin(), raw.end()};
}

} // namespace gc::adapters
