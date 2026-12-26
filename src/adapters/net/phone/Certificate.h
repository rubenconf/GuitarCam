// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include "core/base/Error.h"

#include <chrono>
#include <filesystem>
#include <string>

namespace gc::adapters {

/// What the phone server proves who it is with. Browsers give the camera only to encrypted pages.
struct Certificate {
    /// The certificate that signed the server's, without its key: the only thing a phone has to trust (PEM).
    std::string authorityPem;
    std::string serverPem; ///< the server's own certificate
    std::string keyPem;    ///< the server's private key
};

/// Makes a certificate for an IPv4 address and those that differ only in the last number. The authority's key is thrown
/// away as soon as it has signed, so a phone that trusts the authority trusts this server and nothing else.
[[nodiscard]] Expected<Certificate> makeCertificate(const std::string& address, std::chrono::sys_seconds now);

/// The certificate kept in a folder, when it is still good for this address; a new one, kept there, otherwise. A phone
/// that installed it is not asked again while the PC stays in the same network.
[[nodiscard]] Expected<Certificate> loadOrMakeCertificate(
    const std::filesystem::path& folder, const std::string& address, std::chrono::sys_seconds now);

/// A certificate in the form phones install (DER); empty when the text is not one.
[[nodiscard]] std::string toDer(const std::string& pem);

} // namespace gc::adapters
