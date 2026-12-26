# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
include(Catch)

# gc_add_tests(<suite> SOURCES <files...> LINKS <targets...> [OWN_MAIN])
# One Catch2 executable per suite (a module or adapter); every TEST_CASE becomes a CTest test named
# "<suite>.<test name>", and its tags become CTest labels (so `ctest -L process` selects [process] tests).
# OWN_MAIN: the sources define main() (e.g. to run as a helper process) instead of Catch2WithMain.
function(gc_add_tests suite)
    cmake_parse_arguments(PARSE_ARGV 1 ARG "OWN_MAIN" "" "SOURCES;LINKS")
    set(target ${suite}_tests)
    add_executable(${target} ${ARG_SOURCES})
    if(ARG_OWN_MAIN)
        target_link_libraries(${target} PRIVATE ${ARG_LINKS} Catch2::Catch2)
    else()
        target_link_libraries(${target} PRIVATE ${ARG_LINKS} Catch2::Catch2WithMain)
    endif()
    gc_set_project_warnings(${target})
    # Windows finds DLLs next to the executable; copied before discovery runs the executable (both POST_BUILD, in order).
    # Each test has its own folder: in a shared one, a test that runs locks the DLLs that another one is copying.
    if(WIN32)
        set_target_properties(${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/${target}")
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy -t $<TARGET_FILE_DIR:${target}> $<TARGET_RUNTIME_DLLS:${target}>
            COMMAND_EXPAND_LISTS)
    endif()
    catch_discover_tests(${target} TEST_PREFIX "${suite}." ADD_TAGS_AS_LABELS)
endfunction()

add_subdirectory(support)
add_subdirectory(architecture)
add_subdirectory(unit)
add_subdirectory(contract)
add_subdirectory(integration)
