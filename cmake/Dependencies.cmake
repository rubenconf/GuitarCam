# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# Third-party C++ dependencies, pinned by tag and verified by commit.
#
# A source directory can be overridden with FETCHCONTENT_SOURCE_DIR_<NAME> (for example from a
# personal CMakeUserPresets.json); configuration fails if the overriding checkout is not the pinned
# commit, so the code compiled is always the pinned version.

include(FetchContent)

set(GC_JUCE_TAG "9.0.7")
set(GC_JUCE_COMMIT "ae9ad0d7bc5f7a96d11c69b23c1560132aadb99a")
set(GC_CATCH2_TAG "v3.16.1")
set(GC_CATCH2_COMMIT "08092139210881f01a34e60c5f2fd6afa0ea4024")
set(GC_SPSCQUEUE_TAG "v2.0.1")
set(GC_SPSCQUEUE_COMMIT "cd49c7cb430fbb298d981c1793c0d46348c4c9d5")
set(GC_REPROC_TAG "v14.2.7")
set(GC_REPROC_COMMIT "06034a7fca1ec46eddb4997f7764db89380c5216")
set(GC_HTTPLIB_TAG "v0.70.0")
set(GC_HTTPLIB_COMMIT "1f59c57662156cc07bd7638b68534d90b430dff1")
set(GC_MBEDTLS_TAG "v3.6.8")
set(GC_MBEDTLS_COMMIT "82e69999f91126589a28b70dd75b69fbcabe2711")
set(GC_QRCODEGEN_TAG "v1.8.0")
set(GC_QRCODEGEN_COMMIT "720f62bddb7226106071d4728c292cb1df519ceb")

find_package(Git REQUIRED)

# Fails configuration unless the git checkout in source_dir is at expected_commit.
function(gc_verify_pinned_commit name source_dir expected_commit)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${source_dir}" rev-parse HEAD
        OUTPUT_VARIABLE actual_commit
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "${name}: cannot read the commit of ${source_dir} (not a git checkout?)")
    endif()
    if(NOT actual_commit STREQUAL expected_commit)
        message(FATAL_ERROR "${name}: ${source_dir} is at ${actual_commit}, but the pinned commit is ${expected_commit}")
    endif()
endfunction()

FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG ${GC_JUCE_TAG}
    GIT_SHALLOW TRUE)

# SYSTEM: our -Werror warning policy does not apply to Catch2's headers.
FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG ${GC_CATCH2_TAG}
    GIT_SHALLOW TRUE
    SYSTEM)

# Lock-free single-producer/single-consumer queue for the core, header-only. SYSTEM: our warning policy does not
# apply to its header.
FetchContent_Declare(SPSCQueue
    GIT_REPOSITORY https://github.com/rigtorp/SPSCQueue.git
    GIT_TAG ${GC_SPSCQUEUE_TAG}
    GIT_SHALLOW TRUE
    SYSTEM)

# Child processes for gc_os: the C library only, no tests, examples or install rules.
set(REPROC++ OFF CACHE BOOL "" FORCE)
set(REPROC_TEST OFF CACHE BOOL "" FORCE)
set(REPROC_EXAMPLES OFF CACHE BOOL "" FORCE)
set(REPROC_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(reproc
    GIT_REPOSITORY https://github.com/DaanDeMeyer/reproc.git
    GIT_TAG ${GC_REPROC_TAG}
    GIT_SHALLOW TRUE
    SYSTEM)

# The phone camera's local server: cpp-httplib and the QR code generator are used as plain sources (cmake/Net.cmake), so
# their own build files, if any, are not read.
FetchContent_Declare(cpp-httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG ${GC_HTTPLIB_TAG}
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR sources-only)
FetchContent_Declare(qrcodegen
    GIT_REPOSITORY https://github.com/nayuki/QR-Code-generator.git
    GIT_TAG ${GC_QRCODEGEN_TAG}
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR sources-only)

# Mbed TLS: the static libraries only, with our few settings added to its defaults.
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(MBEDTLS_USER_CONFIG_FILE "${PROJECT_SOURCE_DIR}/cmake/mbedtls/gc_mbedtls_config.h" CACHE FILEPATH "" FORCE)
FetchContent_Declare(MbedTLS
    GIT_REPOSITORY https://github.com/Mbed-TLS/mbedtls.git
    GIT_TAG ${GC_MBEDTLS_TAG}
    GIT_SHALLOW TRUE
    SYSTEM)

# Overridden sources are checked before they are added, so a wrong checkout fails with a clear message.
if(FETCHCONTENT_SOURCE_DIR_JUCE)
    gc_verify_pinned_commit(JUCE "${FETCHCONTENT_SOURCE_DIR_JUCE}" "${GC_JUCE_COMMIT}")
endif()
if(FETCHCONTENT_SOURCE_DIR_CATCH2)
    gc_verify_pinned_commit(Catch2 "${FETCHCONTENT_SOURCE_DIR_CATCH2}" "${GC_CATCH2_COMMIT}")
endif()
if(FETCHCONTENT_SOURCE_DIR_SPSCQUEUE)
    gc_verify_pinned_commit(SPSCQueue "${FETCHCONTENT_SOURCE_DIR_SPSCQUEUE}" "${GC_SPSCQUEUE_COMMIT}")
endif()

if(FETCHCONTENT_SOURCE_DIR_REPROC)
    gc_verify_pinned_commit(reproc "${FETCHCONTENT_SOURCE_DIR_REPROC}" "${GC_REPROC_COMMIT}")
endif()

if(FETCHCONTENT_SOURCE_DIR_CPP-HTTPLIB)
    gc_verify_pinned_commit(cpp-httplib "${FETCHCONTENT_SOURCE_DIR_CPP-HTTPLIB}" "${GC_HTTPLIB_COMMIT}")
endif()
if(FETCHCONTENT_SOURCE_DIR_MBEDTLS)
    gc_verify_pinned_commit(MbedTLS "${FETCHCONTENT_SOURCE_DIR_MBEDTLS}" "${GC_MBEDTLS_COMMIT}")
endif()
if(FETCHCONTENT_SOURCE_DIR_QRCODEGEN)
    gc_verify_pinned_commit(qrcodegen "${FETCHCONTENT_SOURCE_DIR_QRCODEGEN}" "${GC_QRCODEGEN_COMMIT}")
endif()

FetchContent_MakeAvailable(JUCE Catch2 SPSCQueue reproc cpp-httplib MbedTLS qrcodegen)

# Mbed TLS reads our mutex type from here (MBEDTLS_THREADING_ALT).
foreach(library IN ITEMS mbedcrypto mbedx509 mbedtls)
    target_include_directories(${library} PUBLIC "${PROJECT_SOURCE_DIR}/cmake/mbedtls")
endforeach()

# Fetched sources: the tag must still point at the pinned commit.
gc_verify_pinned_commit(JUCE "${juce_SOURCE_DIR}" "${GC_JUCE_COMMIT}")
gc_verify_pinned_commit(Catch2 "${catch2_SOURCE_DIR}" "${GC_CATCH2_COMMIT}")
gc_verify_pinned_commit(SPSCQueue "${spscqueue_SOURCE_DIR}" "${GC_SPSCQUEUE_COMMIT}")
gc_verify_pinned_commit(reproc "${reproc_SOURCE_DIR}" "${GC_REPROC_COMMIT}")
gc_verify_pinned_commit(cpp-httplib "${cpp-httplib_SOURCE_DIR}" "${GC_HTTPLIB_COMMIT}")
gc_verify_pinned_commit(MbedTLS "${mbedtls_SOURCE_DIR}" "${GC_MBEDTLS_COMMIT}")
gc_verify_pinned_commit(qrcodegen "${qrcodegen_SOURCE_DIR}" "${GC_QRCODEGEN_COMMIT}")
