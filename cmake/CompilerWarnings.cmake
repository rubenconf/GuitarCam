# Copyright (C) 2026 Ruben
# SPDX-License-Identifier: AGPL-3.0-only

# Warning policy for GuitarCam's own targets (third-party code keeps its own flags).

function(gc_set_project_warnings target)
    if(MSVC)
        # C4324 ("structure was padded due to alignment specifier") is informational: lock-free queues pad on purpose.
        target_compile_options(${target} PRIVATE /W4 /WX /permissive- /wd4324)
    else()
        target_compile_options(${target} PRIVATE
            -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion -Werror)
    endif()
endfunction()
