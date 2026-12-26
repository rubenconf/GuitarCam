// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

#pragma once

#include <cstdlib>

namespace gc::test {

/// `std::abort` that always ends the process. The MSVC debug runtime otherwise opens a modal "Debug Error!" dialog
/// first, and with nobody there to close it (CI) the test hangs instead of failing.
[[noreturn]] inline void quietAbort()
{
#ifdef _MSC_VER
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
    std::abort();
}

} // namespace gc::test
