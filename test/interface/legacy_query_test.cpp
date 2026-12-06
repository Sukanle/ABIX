/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#include "test_common.hpp"

#include "SKL/ABIX/Interface/Discovery.h"

TEST_CASE("discovery fails closed on a legacy _v1-only provider", "[interface][discovery][legacy]") {
    skl::abix::dll::Object lib;
    skl::abix::dll::LoadOptions options;
    options.mode = skl::abix::dll::LoadMode::raw;
    REQUIRE(lib.load(dll_path("legacy_query_dll").c_str(), options));

    using namespace skl::abix::poly;
    ModuleCatalog<> registry;
    ModuleControl control;
    control.name = "legacy_query_dll";

    const DiscoveryResult discovery = discover_module(lib, control, registry);
    CHECK_FALSE(discovery.ok());
    CHECK(discovery.manifest == ManifestStatus::null_manifest);
    CHECK(discovery.registration == ModuleStatus::invalid_manifest);
    CHECK(discovery.legacy_symbol);
    CHECK(registry.module_count() == 0);
}
