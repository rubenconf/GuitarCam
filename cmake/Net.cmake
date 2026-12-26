# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# gc_net: the libraries of the phone camera's local server, for the gc_net_* adapters only: cpp-httplib (the HTTPS server),
# Mbed TLS (its encryption and its certificate) and Nayuki's QR code generator.
add_library(gc_net STATIC "${qrcodegen_SOURCE_DIR}/cpp/qrcodegen.cpp")

target_compile_definitions(gc_net PUBLIC CPPHTTPLIB_MBEDTLS_SUPPORT)

# SYSTEM: our strict warnings (-Werror) apply to our code, not to these headers.
target_include_directories(gc_net SYSTEM PUBLIC "${cpp-httplib_SOURCE_DIR}" "${qrcodegen_SOURCE_DIR}/cpp")

find_package(Threads REQUIRED)
target_link_libraries(gc_net PUBLIC MbedTLS::mbedtls MbedTLS::mbedx509 MbedTLS::mbedcrypto Threads::Threads
    $<$<PLATFORM_ID:Windows>:ws2_32> $<$<PLATFORM_ID:Windows>:crypt32>)

# gc_add_embedded_file(<name> HEADER <header> NAMESPACE <namespace> SYMBOL <symbol> FILE <file>)
# Embeds one text file in a data-only library, for the adapters that have no JUCE (see gc_add_resources).
function(gc_add_embedded_file name)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "" "HEADER;NAMESPACE;SYMBOL;FILE" "")
    # Configure again when the file changes.
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ARG_FILE}")
    file(READ "${ARG_FILE}" bytes HEX)
    string(REGEX REPLACE "(................................)" "\\1\n" bytes "${bytes}")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${bytes}")
    set(folder "${CMAKE_CURRENT_BINARY_DIR}/${name}")
    file(CONFIGURE OUTPUT "${folder}/${ARG_HEADER}" @ONLY CONTENT [[
#pragma once

#include <string_view>

namespace @ARG_NAMESPACE@ {
extern const std::string_view @ARG_SYMBOL@;
}
]])
    file(CONFIGURE OUTPUT "${folder}/${name}.cpp" @ONLY CONTENT [[
#include "@ARG_HEADER@"

namespace @ARG_NAMESPACE@ {
namespace {
const unsigned char bytes[] = {
@bytes@
};
} // namespace
const std::string_view @ARG_SYMBOL@{reinterpret_cast<const char*>(bytes), sizeof(bytes)};
} // namespace @ARG_NAMESPACE@
]])
    add_library(${name} STATIC "${folder}/${name}.cpp")
    target_include_directories(${name} PUBLIC "${folder}")
    gc_mark_resource_library(${name})
endfunction()
