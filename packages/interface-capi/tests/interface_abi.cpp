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

module;
#include "SKL/ABIX/CABI/InterfaceLifecycle.h"

export module skl.abix.test.interface_capi_tests_interface_abi;

import std.compat;

import skl.abix.interface;
import skl.abix.dll;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::dll::Object;
using skl::abix::owner::Handle;
using skl::abix::poly::InterfaceId;

namespace interface_plugin {
inline constexpr InterfaceId counter_interface{0X1F2E3D4CULL, 0X5A6B7C8DULL};
inline constexpr uint32_t counter_interface_version = 1;
}   // namespace interface_plugin

namespace owner_plugin {
inline constexpr InterfaceId counter_interface{0X2A3B4C5DULL, 0X6E7F8091ULL};
inline constexpr uint32_t counter_interface_version = 1;
using CreateFn = Handle (*)(int base);
}   // namespace owner_plugin

UTest case_2{
    "interface C ABI discovers, registers, leases and unregisters", tag{"[interface][cabi]"}, [] {
        Object lib;
        expect(fatal(static_cast<bool>(lib.load(dll_path("interface_dll").c_str()))));

        abix_module_control *control = abix_module_control_create();
        abix_interface_catalog *catalog = abix_interface_catalog_create();
        expect(fatal(static_cast<bool>(control != nullptr)));
        expect(fatal(static_cast<bool>(catalog != nullptr)));
        abix_module_control_set_name(control, "interface_dll");

        expect(static_cast<bool>(abix_interface_lifecycle_version() == ABIX_INTERFACE_LIFECYCLE_VERSION));
        expect(static_cast<bool>(abix_interface_catalog_module_capacity() == 64));
        expect(static_cast<bool>(abix_interface_catalog_interface_capacity() == 512));

        expect(fatal(static_cast<bool>(
            abix_module_discover(lib.module(), lib.module_path(), control, catalog) == ABIX_SUCCESS)));
        expect(static_cast<bool>(abix_interface_catalog_module_count(catalog) == 1));
        expect(static_cast<bool>(abix_interface_catalog_interface_count(catalog) == 1));
        expect(static_cast<bool>(abix_module_control_instance(control) != 0));

        const abix_interface_id id{interface_plugin::counter_interface.lo, interface_plugin::counter_interface.hi};
        abix_interface_binding binding{};
        expect(fatal(static_cast<bool>(
            abix_interface_find(catalog, id, interface_plugin::counter_interface_version, &binding) == ABIX_SUCCESS)));
        expect(static_cast<bool>(binding.method_count == 1));
        expect(static_cast<bool>(binding.methods != nullptr));
        expect(static_cast<bool>(binding.module_instance == abix_module_control_instance(control)));

        expect(static_cast<bool>(abix_lease_count(control) == 0));
        expect(fatal(static_cast<bool>(abix_lease_acquire(control) == ABIX_SUCCESS)));
        expect(static_cast<bool>(abix_lease_count(control) == 1));
        // Unloading while a lease is held is refused; the catalog entry stays.
        expect(static_cast<bool>(
            abix_interface_unregister(catalog, abix_module_control_instance(control)) == ABIX_ERROR_BUSY));
        expect(static_cast<bool>(abix_interface_catalog_module_count(catalog) == 1));
        expect(fatal(static_cast<bool>(abix_lease_release(control) == ABIX_SUCCESS)));
        expect(static_cast<bool>(abix_lease_count(control) == 0));
        expect(static_cast<bool>(abix_wait_idle(control, 100) == ABIX_SUCCESS));

        expect(fatal(static_cast<bool>(
            abix_interface_unregister(catalog, abix_module_control_instance(control)) == ABIX_SUCCESS)));
        expect(static_cast<bool>(abix_interface_catalog_module_count(catalog) == 0));
        expect(static_cast<bool>(abix_interface_find(catalog, id, 0, &binding) == ABIX_ERROR_NOT_FOUND));

        abix_interface_catalog_destroy(catalog);
        abix_module_control_destroy(control);
    }};
