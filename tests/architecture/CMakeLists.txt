# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# Architecture tests: the CMake link rules and the include rules reject violations.

# --- CMake link rules: configure the fixture graph once per scenario --------------------------
set(module_fixture "${CMAKE_CURRENT_SOURCE_DIR}/modules")

function(gc_add_module_rule_test case expected_output)
    add_test(NAME architecture.modules.${case}
        COMMAND "${CMAKE_COMMAND}"
            -S "${module_fixture}"
            -B "${CMAKE_CURRENT_BINARY_DIR}/modules-${case}"
            -G "${CMAKE_GENERATOR}"
            "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
            "-DGC_CMAKE_DIR=${PROJECT_SOURCE_DIR}/cmake"
            "-DCASE=${case}")
    # CMake wraps long messages: any space in the expectation may be a line break plus indentation.
    string(REPLACE " " "[\n ]+" expected_regex "${expected_output}")
    set_tests_properties(architecture.modules.${case} PROPERTIES
        PASS_REGULAR_EXPRESSION "${expected_regex}"
        LABELS architecture)
endfunction()

gc_add_module_rule_test(valid "Architecture check: [0-9]+ module targets follow the dependency rules")
gc_add_module_rule_test(core_links_framework "the architecture: gc_audio -> gc_juce")
gc_add_module_rule_test(core_links_sibling "the architecture: gc_audio -> gc_video")
gc_add_module_rule_test(unknown_core_module "Architecture violation: gc_utils is not a known core module")
gc_add_module_rule_test(adapter_two_frameworks "Architecture violation: gc_juce_audio_files may not use gc_ffmpeg")
gc_add_module_rule_test(adapter_wrong_framework "Architecture violation: gc_juce_store may not use gc_ffmpeg")
gc_add_module_rule_test(adapter_uses_net "Architecture violation: gc_juce_store may not use gc_net")
gc_add_module_rule_test(adapter_links_adapter "the architecture: gc_juce_ui -> gc_juce_audio_device")
gc_add_module_rule_test(adapter_uses_os "Architecture violation: only gc_ffmpeg_cli may use gc_os, not gc_juce_runtime")
gc_add_module_rule_test(adapter_resource_not_data "Architecture violation: gc_juce_ui embeds gc_ffmpeg, which is not a resource library")
gc_add_module_rule_test(adapter_bad_name "Architecture violation: adapter name gc_qt_ui")

# --- Include rules: tools/check-includes on fixture trees and on the real sources ---------------
# The script is bash and only reads source text, so its result does not depend on the platform: it runs where
# bash does (Linux), not on Windows.
if(WIN32)
    return()
endif()

set(check_includes "${PROJECT_SOURCE_DIR}/tools/check-includes")
set(include_fixtures "${CMAKE_CURRENT_SOURCE_DIR}/includes")

function(gc_add_include_rule_test case expected_output)
    add_test(NAME architecture.includes.${case}
        COMMAND "${check_includes}" "${include_fixtures}/${case}/src")
    set_tests_properties(architecture.includes.${case} PROPERTIES
        PASS_REGULAR_EXPRESSION "${expected_output}"
        LABELS architecture)
endfunction()

gc_add_include_rule_test(valid "check-includes: OK")
gc_add_include_rule_test(core_includes_juce "core may include only standard C\\+\\+ headers: #include <juce_core/juce_core.h>")
gc_add_include_rule_test(core_includes_os "core may include only standard C\\+\\+ headers: #include <windows.h>")
gc_add_include_rule_test(core_includes_adapter "core may include only core headers: #include \"adapters/juce/ui/Theme.h\"")
gc_add_include_rule_test(adapter_includes_adapter "adapter may include only core headers and its own headers: #include \"adapters/juce/audio_device/DeviceAdapter.h\"")
gc_add_include_rule_test(juce_module_not_allowed "JUCE module not allowed for adapters/juce/store")
gc_add_include_rule_test(ffmpeg_in_juce_adapter "FFmpeg headers only in FFmpeg adapters")

add_test(NAME architecture.includes.sources COMMAND "${check_includes}" "${PROJECT_SOURCE_DIR}/src")
set_tests_properties(architecture.includes.sources PROPERTIES LABELS architecture)
