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
#include "SKL/ABIX/CABI/Runtime.h"

export module skl.abix.test.interface_tests_dso_state;

import std.compat;

import skl.abix.interface;
import skl.abix.dll;
import skl.abix.rcu;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::load_plugin;

using skl::abix::dll::Object;
using skl::abix::rcu::Domain;

using skl::abix::poly::next_module_instance_id;

// Process-wide runtime state must not be duplicated per DSO.
//
// Both probe modules are built with CXX_VISIBILITY_PRESET=hidden (abi_add_dll),
// which is exactly the configuration that used to give each DSO its own
// skl::abix::rcu::DomainProxy::process() and the module-id/pool owners. The split runtime libraries
// export one owner of each state, so the addresses and the values agree across
// the host and both modules.

using DomainFn = void *(*)();
using PoolFn = void *(*)();
using NextIdFn = uint64_t (*)();

struct DSOProbe {
    Object lib;
    DomainFn domain = nullptr;
    PoolFn pool = nullptr;
    NextIdFn next_id = nullptr;

    bool open(const char *name, const char *suffix) {
        std::string reason;
        if (!load_plugin(lib, name, reason)) {
            (void)0 /* WARN: reason */;
            return false;
        }
        const std::string domain_symbol = std::string("abix_test_runtime_domain_") + suffix;
        const std::string pool_symbol = std::string("abix_test_runtime_pool_") + suffix;
        const std::string id_symbol = std::string("abix_test_runtime_next_id_") + suffix;

        domain = reinterpret_cast<DomainFn>(lib.find_symbol(domain_symbol.c_str()));
        pool = reinterpret_cast<PoolFn>(lib.find_symbol(pool_symbol.c_str()));
        next_id = reinterpret_cast<NextIdFn>(lib.find_symbol(id_symbol.c_str()));
        expect(fatal(static_cast<bool>(domain != nullptr)));
        expect(fatal(static_cast<bool>(pool != nullptr)));
        expect(fatal(static_cast<bool>(next_id != nullptr)));
        return true;
    }
};

UTest case_1641{"RT-01.hidden DSOs share the split process runtime state", tag{"[rcu][dso][runtime]"}, [] {
                    DSOProbe a;
                    DSOProbe b;
                    if (!a.open("runtime_dso_a", "a")) return;
                    if (!b.open("runtime_dso_b", "b")) return;

                    // RCU: the host and both modules must see one domain.
                    void *host_domain = &skl::abix::rcu::DomainProxy::process();
                    expect(static_cast<bool>(a.domain() == host_domain));
                    expect(static_cast<bool>(b.domain() == host_domain));
                    expect(static_cast<bool>(a.domain() == b.domain()));

                    // Pool: the recycle bin is its own shared library and must also be unique.
                    void *host_pool = ::abix_runtime_slot_pool(::abix_runtime_process());
                    expect(static_cast<bool>(a.pool() == host_pool));
                    expect(static_cast<bool>(b.pool() == host_pool));
                    expect(static_cast<bool>(a.pool() == b.pool()));

                    // Module ids come from the RCU/runtime identity library.
                    const uint64_t host_id = next_module_instance_id();
                    const uint64_t id_a = a.next_id();
                    const uint64_t id_b = b.next_id();
                    expect(static_cast<bool>(host_id != id_a));
                    expect(static_cast<bool>(host_id != id_b));
                    expect(static_cast<bool>(id_a != id_b));

                    const uint64_t host_id2 = next_module_instance_id();
                    const uint64_t id_a2 = a.next_id();
                    expect(static_cast<bool>(host_id2 > host_id));
                    expect(static_cast<bool>(id_a2 > id_a));
                    expect(static_cast<bool>(host_id2 != id_a2));
                }};

UTest case_2850{"RT-01.a cached domain pointer survives DSO unload/reload", tag{"[rcu][dso][runtime]"}, [] {
                    void *host_domain = &skl::abix::rcu::DomainProxy::process();

                    // The per-image `instance()` cache must not become a second owner: unloading
                    // and reloading a DSO discards that image's static, and the fresh image has
                    // to resolve the same process-wide domain again.
                    void *first = nullptr;
                    {
                        DSOProbe probe;
                        if (!probe.open("runtime_dso_a", "a")) return;
                        first = probe.domain();
                        expect(static_cast<bool>(first == host_domain));
                        probe.lib.force_unload();
                    }

                    DSOProbe reloaded;
                    if (!reloaded.open("runtime_dso_a", "a")) return;
                    expect(static_cast<bool>(reloaded.domain() == host_domain));
                    expect(static_cast<bool>(reloaded.domain() == first));
                }};
