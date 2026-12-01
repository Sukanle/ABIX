/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */
#include "test_common.hpp"

TEST_CASE("CAP-01.default capacities are host-sized and explicit", "[interface][capacity]") {
    using namespace skl::abix;

    STATIC_REQUIRE(poly::InterfaceRegistry<>::capacity() >= 256);
    STATIC_REQUIRE(poly::InterfaceRegistry<>::method_capacity() >= 1'024);
    STATIC_REQUIRE(poly::ModuleRegistry<>::module_capacity() >= 64);
    STATIC_REQUIRE(poly::ModuleRegistry<>::interface_capacity() >= 512);
    STATIC_REQUIRE(poly::InterfaceRef<>::method_capacity() >= 64);
    STATIC_REQUIRE(runtime::Registry<>::capacity() >= 256);
    STATIC_REQUIRE(metadata::Registry<>::capacity() >= 256);

    CHECK(poly::InterfaceRegistry<>::capacity() == SKL_ABIX_INTERFACE_REGISTRY_CAPACITY);
    CHECK(poly::ModuleRegistry<>::module_capacity() == SKL_ABIX_MODULE_REGISTRY_CAPACITY);
    CHECK(poly::ModuleRegistry<>::interface_capacity() == SKL_ABIX_MODULE_INTERFACE_CAPACITY);
    CHECK(poly::InterfaceRef<>::method_capacity() == SKL_ABIX_INTERFACE_REF_METHODS);
    CHECK(runtime::Registry<>::capacity() == SKL_ABIX_RUNTIME_REGISTRY_CAPACITY);
}
