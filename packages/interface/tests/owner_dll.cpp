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
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.interface_tests_owner_dll;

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
using abix::test::file_exists;

using skl::abix::poly::bind_interface_raw;
using skl::abix::poly::discover_module;
using skl::abix::poly::DiscoveryResult;
using skl::abix::poly::ModuleCatalog;
using skl::abix::poly::ModuleControl;
using skl::abix::poly::ModuleStatus;

namespace interface_plugin {
inline constexpr skl::abix::poly::InterfaceId counter_interface{0X1F2E3D4CULL, 0X5A6B7C8DULL};
inline constexpr uint32_t counter_interface_version = 1;
}   // namespace interface_plugin

namespace owner_plugin {
inline constexpr skl::abix::poly::InterfaceId counter_interface{0X2A3B4C5DULL, 0X6E7F8091ULL};
inline constexpr uint32_t counter_interface_version = 1;
using CreateFn = skl::abix::owner::Handle (*)(int base);
}   // namespace owner_plugin

UTest case_117{"13.owner and interface across a DLL", tag{"[interface][owner]"}, [] {
                   skl::abix::dll::Object lib;
                   if (!lib.load(dll_path("owner_dll").c_str())) {
                       (void)0 /* WARN: "missing owner_dll, skip" */;
                       return;
                   }

                   ModuleCatalog<> registry;
                   ModuleControl control;
                   control.name = "owner_dll";
                   const DiscoveryResult discovery = discover_module(lib, control, registry);
                   expect(fatal(static_cast<bool>(discovery.ok())));

                   const auto *binding =
                       registry.find_first(owner_plugin::counter_interface, owner_plugin::counter_interface_version);
                   expect(fatal(static_cast<bool>(binding != nullptr)));

                   // Create an object through the provider's entry point. The returned POD
                   // handle carries the creator's destroy entry; the consumer never sees the
                   // Counter layout.
                   using CreateFn = skl::abix::owner::Handle (*)(int);
                   auto create = reinterpret_cast<CreateFn>(lib.find_symbol("owner_counter_create"));
                   expect(fatal(static_cast<bool>(create != nullptr)));
                   const skl::abix::owner::Handle raw = create(40);
                   expect(fatal(static_cast<bool>(skl::abix::owner::valid(raw))));

                   {
                       // Adopt with the module lease: the object can only be released while the
                       // module that must destroy it is still loaded.
                       const skl::abix::owner::guard object = skl::abix::owner::guard::adopt(raw, control);
                       expect(fatal(static_cast<bool>(object.valid())));
                       expect(fatal(static_cast<bool>(object.leased())));

                       auto bound = bind_interface_raw(*binding, object.object());
                       expect(fatal(static_cast<bool>(bound.valid())));
                       using AddFn = int (*)(const void *, int);
                       const auto add = bound.ref.method<AddFn>(0);
                       expect(fatal(static_cast<bool>(add != nullptr)));
                       expect(static_cast<bool>(add(bound.ref.object(), 2) == 42));

                       // A live owner handle keeps the module from unloading.
                       expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::BUSY)));
                   }

                   // The handle went out of scope: destroy ran inside the DLL and the lease was
                   // released, so the module can unload.
                   expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::OK)));
                   expect(fatal(static_cast<bool>(registry.find_first(owner_plugin::counter_interface) == nullptr)));
                   expect(fatal(static_cast<bool>(lib.unload())));
               }};

// M3.5/M3.6: the Interface/Owner lifecycle across an isolated CRT. The MinGW
// host loads an MSVC-compiled owner_dll, so the object is allocated and destroyed
// inside the DLL's CRT (only an opaque POD handle crosses), and the module lease
// pins the DLL (its CRT) while the object is alive.
UTest case_2522{"13b.owner and interface across a cross-CRT MSVC DLL", tag{"[interface][owner][msvc]"}, [] {
#ifdef SKL_ABIX_WINDOWS
                    const std::string variant = "./variants/msvc_x64/owner_dll/owner_dll.dll";
                    if (!file_exists(variant)) {
                        (void)0 /* WARN: "missing MSVC owner_dll variant "
                             << variant
                             << " (run tools/build_variants.py --with-msvc first), skip cross-CRT owner test" */
                            ;
                        return;
                    }
                    skl::abix::dll::Object lib;
                    expect(fatal(static_cast<bool>(lib.load(variant.c_str()))));

                    ModuleCatalog<> registry;
                    ModuleControl control;
                    control.name = "owner_dll(msvc)";
                    expect(fatal(static_cast<bool>(discover_module(lib, control, registry).ok())));

                    const auto *binding =
                        registry.find_first(owner_plugin::counter_interface, owner_plugin::counter_interface_version);
                    expect(fatal(static_cast<bool>(binding != nullptr)));

                    using CreateFn = skl::abix::owner::Handle (*)(int);
                    auto create = reinterpret_cast<CreateFn>(lib.find_symbol("owner_counter_create"));
                    expect(fatal(static_cast<bool>(create != nullptr)));
                    const skl::abix::owner::Handle raw = create(40);
                    expect(fatal(static_cast<bool>(skl::abix::owner::valid(raw))));

                    {
                        // Adopt with the module lease: destroy stays in the MSVC DLL's CRT.
                        const skl::abix::owner::guard object = skl::abix::owner::guard::adopt(raw, control);
                        expect(fatal(static_cast<bool>(object.valid())));
                        auto bound = bind_interface_raw(*binding, object.object());
                        expect(fatal(static_cast<bool>(bound.valid())));
                        using AddFn = int (*)(const void *, int);
                        const auto add = bound.ref.method<AddFn>(0);
                        expect(fatal(static_cast<bool>(add != nullptr)));
                        expect(static_cast<bool>(add(bound.ref.object(), 2) == 42));
                        // The live owner handle keeps the module (and its CRT) from unloading.
                        expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::BUSY)));
                    }

                    expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::OK)));
                    expect(fatal(static_cast<bool>(lib.unload())));
#else

#endif
                }};
