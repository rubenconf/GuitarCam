# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# Test doubles shared by test suites (fakes that honour a port's contract).
add_library(gc_test_support INTERFACE)
target_include_directories(gc_test_support INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(gc_test_support INTERFACE gc_base)
