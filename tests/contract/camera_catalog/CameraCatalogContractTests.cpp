// Copyright (C) 2026 Ruben
// SPDX-License-Identifier: AGPL-3.0-only

// CameraCatalog contract: the fake and the OS adapter. On CI there is no camera: the adapter
// must still answer, with an empty list.

#include "adapters/os/OsCameraCatalog.h"
#include "support/FakeCameraCatalog.h"

#include <catch2/catch_template_test_macros.hpp>
#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>

namespace {

struct FakeWithCamera {
    gc::test::FakeCameraCatalog catalog;
    FakeWithCamera() { catalog.setDevices({gc::test::testCamera()}); }
};

struct Os {
    gc::adapters::OsCameraCatalog catalog;
};

} // namespace

TEMPLATE_TEST_CASE("A camera catalogue lists usable cameras with valid modes", "[contract][camera]", FakeWithCamera, Os)
{
    TestType subject;
    const auto devices = subject.catalog.list();

    REQUIRE(devices.has_value());
    std::set<std::string> ids;
    for (const auto& device : devices.value()) {
        INFO(device.id);
        CHECK_FALSE(device.id.empty());
        CHECK(ids.insert(device.id).second);
        CHECK_FALSE(device.modes.empty());
        for (const auto& mode : device.modes) {
            CHECK(mode.width > 0);
            CHECK(mode.height > 0);
            CHECK(mode.fps.perSecond() > 0.0);
            CHECK_FALSE(mode.formatName.empty());
        }
    }
    // Asking twice gives the same answer while nothing is plugged in or out.
    const auto again = subject.catalog.list();
    REQUIRE(again.has_value());
    CHECK(again.value() == devices.value());
}
