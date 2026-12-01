/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */
#include "test_common.hpp"

TEST_CASE("CAP-01.default capacities are host-sized and explicit", "[interface][capacity]") {
    using namespace skl::abix;

    STATIC_REQUIRE(poly::InterfaceCatalog<>::capacity() >= 256);
    STATIC_REQUIRE(poly::InterfaceCatalog<>::method_capacity() >= 1'024);
    STATIC_REQUIRE(poly::ModuleCatalog<>::module_capacity() >= 64);
    STATIC_REQUIRE(poly::ModuleCatalog<>::interface_capacity() >= 512);
    STATIC_REQUIRE(poly::InterfaceRef<>::method_capacity() >= 64);
    STATIC_REQUIRE(runtime::TypeRegistry<>::capacity() >= 256);
    STATIC_REQUIRE(metadata::TypeRegistry<>::capacity() >= 256);

    CHECK(poly::InterfaceCatalog<>::capacity() == SKL_ABIX_INTERFACE_REGISTRY_CAPACITY);
    CHECK(poly::ModuleCatalog<>::module_capacity() == SKL_ABIX_MODULE_REGISTRY_CAPACITY);
    CHECK(poly::ModuleCatalog<>::interface_capacity() == SKL_ABIX_MODULE_INTERFACE_CAPACITY);
    CHECK(poly::InterfaceRef<>::method_capacity() == SKL_ABIX_INTERFACE_REF_METHODS);
    CHECK(runtime::TypeRegistry<>::capacity() == SKL_ABIX_RUNTIME_REGISTRY_CAPACITY);
}
