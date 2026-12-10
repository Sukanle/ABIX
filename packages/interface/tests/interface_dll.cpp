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

import std.compat;

import skl.abix.interface;
import skl.abix.error;
import skl.abix.dll;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::poly::INVALID_MODULE_INSTANCE;

using skl::abix::dll::Object;
using skl::abix::owner::Handle;
using skl::abix::poly::DiscoveryResult;
using skl::abix::poly::InterfaceId;
using skl::abix::poly::ManifestStatus;
using skl::abix::poly::ModuleCatalog;
using skl::abix::poly::ModuleControl;
using skl::abix::poly::ModuleStatus;

namespace interface_plugin {
inline constexpr InterfaceId counter_interface{0X1F2E3D4CULL, 0X5A6B7C8DULL};
inline constexpr uint32_t counter_interface_version = 1;
}   // namespace interface_plugin

namespace owner_plugin {
inline constexpr InterfaceId counter_interface{0X2A3B4C5DULL, 0X6E7F8091ULL};
inline constexpr uint32_t counter_interface_version = 1;
using CreateFn = Handle (*)(int base);
}   // namespace owner_plugin

UTest case_117{
    "12.interface discovery and dispatch across a DLL", tag{"[interface]"}, [] {
        Object lib;
        if (!lib.load(dll_path("interface_dll").c_str())) {
            (void)0 /* WARN: "missing interface_dll, skip" */;
            return;
        }

        ModuleCatalog<> registry;
        ModuleControl control;
        control.name = "interface_dll";

        // Discover through the fixed entry, validate the manifest and register.
        const DiscoveryResult discovery = discover_module(lib, control, registry);
        expect(fatal(static_cast<bool>(discovery.manifest == ManifestStatus::OK)));
        expect(fatal(static_cast<bool>(discovery.registration == ModuleStatus::OK)));
        expect(fatal(static_cast<bool>(control.id != INVALID_MODULE_INSTANCE)));
        expect(fatal(static_cast<bool>(registry.module_count() == 1)));

        const auto *binding =
            registry.find_first(interface_plugin::counter_interface, interface_plugin::counter_interface_version);
        expect(fatal(static_cast<bool>(binding != nullptr)));
        expect(fatal(static_cast<bool>(binding->module == control.id)));

        // The provider's object handle comes from its own exported symbol; the
        // interface table never exposes the counter layout.
        using InstanceFn = const void *(*)(void);
        auto instance = reinterpret_cast<InstanceFn>(lib.find_symbol("interface_instance"));
        expect(fatal(static_cast<bool>(instance != nullptr)));
        void *object = const_cast<void *>(instance());
        expect(fatal(static_cast<bool>(object != nullptr)));

        {
            auto bound = bind_interface_raw(*binding, object);
            expect(fatal(static_cast<bool>(bound.valid())));
            using AddFn = int (*)(const void *, int);
            const auto add = bound.ref.method<AddFn>(0);
            expect(fatal(static_cast<bool>(add != nullptr)));
            expect(static_cast<bool>(add(bound.ref.object(), 5) == 105));
        }

        // With the binding's lease released, the module unloads and its bindings
        // are retired: a stale cached pointer can never be called.
        expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::OK)));
        expect(fatal(static_cast<bool>(registry.find_first(interface_plugin::counter_interface) == nullptr)));
        expect(fatal(static_cast<bool>(lib.unload())));
    }};

// A lease takes an OS-level reference to the module (Windows: GetModuleHandleEx
// on the base address; POSIX: dlopen by path), so force-unloading the Object
// must not unmap it while the lease is held: the adapter lives in the DLL and
// stays callable. Releasing the lease lets the module unload.
UTest case_2366{"12b.interface lease keeps the module mapped across unload", tag{"[interface]"}, [] {
                    skl::abix::dll::Object lib;
                    if (!lib.load(dll_path("interface_dll").c_str())) {
                        (void)0 /* WARN: "missing interface_dll, skip" */;
                        return;
                    }

                    ModuleCatalog<> registry;
                    ModuleControl control;
                    control.name = "interface_dll";
                    expect(fatal(static_cast<bool>(discover_module(lib, control, registry).ok())));
                    expect(static_cast<bool>(control.module_handle != nullptr));
                    expect(static_cast<bool>(control.pin != nullptr));

                    const auto *binding = registry.find_first(
                        interface_plugin::counter_interface, interface_plugin::counter_interface_version);
                    expect(fatal(static_cast<bool>(binding != nullptr)));

                    using InstanceFn = const void *(*)(void);
                    auto instance = reinterpret_cast<InstanceFn>(lib.find_symbol("interface_instance"));
                    expect(fatal(static_cast<bool>(instance != nullptr)));
                    void *object = const_cast<void *>(instance());

                    {
                        auto bound = bind_interface_raw(*binding, object);
                        expect(fatal(static_cast<bool>(bound.valid())));
                        using AddFn = int (*)(const void *, int);
                        const auto add = bound.ref.method<AddFn>(0);
                        expect(fatal(static_cast<bool>(add != nullptr)));
                        expect(static_cast<bool>(add(bound.ref.object(), 5) == 105));

                        // The lease holds an OS reference: unmapping now would be a use-after-
                        // free, but the pin keeps the DLL mapped so the adapter still works.
                        lib.force_unload();
                        expect(static_cast<bool>(add(bound.ref.object(), 7) == 107));
                    }

                    expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::OK)));
                    lib.unload();
                }};
