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
import skl.abix.conf;
import skl.abix.metadata;
import skl.abix.runtime;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::INTERFACE_REF_METHODS;
using skl::abix::INTERFACE_REGISTRY_CAPACITY;
using skl::abix::MODULE_INTERFACE_CAPACITY;
using skl::abix::MODULE_REGISTRY_CAPACITY;
using skl::abix::RUNTIME_REGISTRY_CAPACITY;

using skl::abix::poly::InterfaceCatalog;
using skl::abix::poly::InterfaceRef;
using skl::abix::poly::ModuleCatalog;
using skl::abix::poly::OwningInterfaceCatalog;

namespace runtime = skl::abix::runtime;
namespace metadata = skl::abix::metadata;

UTest case_116{"CAP-01.default capacities are host-sized and explicit", tag{"[interface][capacity]"}, [] {
                   static_assert(InterfaceCatalog<>::capacity() >= 256);
                   static_assert(InterfaceCatalog<>::method_capacity() == 0);
                   static_assert(OwningInterfaceCatalog<>::method_capacity() >= 1'024);
                   static_assert(ModuleCatalog<>::module_capacity() >= 64);
                   static_assert(ModuleCatalog<>::interface_capacity() >= 512);
                   static_assert(InterfaceRef<>::method_capacity() >= 64);
                   static_assert(runtime::TypeRegistry<>::capacity() >= 256);
                   static_assert(metadata::TypeRegistry<>::capacity() >= 256);

                   expect(static_cast<bool>(InterfaceCatalog<>::capacity() == INTERFACE_REGISTRY_CAPACITY));

                   // Pay-for-what-you-use: a borrowing catalog has no method storage.
                   static_assert(sizeof(InterfaceCatalog<4>) < sizeof(OwningInterfaceCatalog<4>));
                   static_assert(sizeof(InterfaceCatalog<8>) < sizeof(OwningInterfaceCatalog<8>));
                   expect(static_cast<bool>(ModuleCatalog<>::module_capacity() == MODULE_REGISTRY_CAPACITY));
                   expect(static_cast<bool>(ModuleCatalog<>::interface_capacity() == MODULE_INTERFACE_CAPACITY));
                   expect(static_cast<bool>(InterfaceRef<>::method_capacity() == INTERFACE_REF_METHODS));
                   expect(static_cast<bool>(runtime::TypeRegistry<>::capacity() == RUNTIME_REGISTRY_CAPACITY));
               }};
