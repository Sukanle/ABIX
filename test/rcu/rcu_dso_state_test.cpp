/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// Process-wide runtime state must not be duplicated per DSO.
//
// Both probe modules are built with CXX_VISIBILITY_PRESET=hidden (abi_add_dll),
// which is exactly the configuration that used to give each DSO its own
// Domain::instance() and the module-id/pool owners. The split runtime libraries
// export one owner of each state, so the addresses and the values agree across
// the host and both modules.

#include "test_common.hpp"

#include "SKL/ABIX/Runtime/ModuleId.h"

namespace {

using DomainFn = void *(*)();
using PoolFn = void *(*)();
using NextIdFn = uint64_t (*)();

struct DsoProbe {
    skl::abix::dll::Object lib;
    DomainFn domain = nullptr;
    PoolFn pool = nullptr;
    NextIdFn next_id = nullptr;

    bool open(const char *name, const char *suffix) {
        std::string reason;
        if (!load_plugin(lib, name, reason)) {
            WARN(reason);
            return false;
        }
        const std::string domain_symbol = std::string("abix_test_runtime_domain_") + suffix;
        const std::string pool_symbol = std::string("abix_test_runtime_pool_") + suffix;
        const std::string id_symbol = std::string("abix_test_runtime_next_id_") + suffix;

        domain = reinterpret_cast<DomainFn>(lib.find_symbol(domain_symbol.c_str()));
        pool = reinterpret_cast<PoolFn>(lib.find_symbol(pool_symbol.c_str()));
        next_id = reinterpret_cast<NextIdFn>(lib.find_symbol(id_symbol.c_str()));
        REQUIRE(domain != nullptr);
        REQUIRE(pool != nullptr);
        REQUIRE(next_id != nullptr);
        return true;
    }
};

}   // namespace

TEST_CASE("RT-01.hidden DSOs share the split process runtime state", "[rcu][dso][runtime]") {
    DsoProbe a;
    DsoProbe b;
    if (!a.open("runtime_dso_a", "a")) return;
    if (!b.open("runtime_dso_b", "b")) return;

    // RCU: the host and both modules must see one domain.
    void *host_domain = &skl::abix::rcu::Domain::instance();
    CHECK(a.domain() == host_domain);
    CHECK(b.domain() == host_domain);
    CHECK(a.domain() == b.domain());

    // Pool: the recycle bin is its own shared library and must also be unique.
    void *host_pool = ::abix_runtime_slot_pool(::abix_runtime_process());
    CHECK(a.pool() == host_pool);
    CHECK(b.pool() == host_pool);
    CHECK(a.pool() == b.pool());

    // Module ids come from the RCU/runtime identity library.
    const uint64_t host_id = skl::abix::poly::next_module_instance_id();
    const uint64_t id_a = a.next_id();
    const uint64_t id_b = b.next_id();
    CHECK(host_id != id_a);
    CHECK(host_id != id_b);
    CHECK(id_a != id_b);

    const uint64_t host_id2 = skl::abix::poly::next_module_instance_id();
    const uint64_t id_a2 = a.next_id();
    CHECK(host_id2 > host_id);
    CHECK(id_a2 > id_a);
    CHECK(host_id2 != id_a2);
}

TEST_CASE("RT-01.a cached domain pointer survives DSO unload/reload", "[rcu][dso][runtime]") {
    void *host_domain = &skl::abix::rcu::Domain::instance();

    // The per-image `instance()` cache must not become a second owner: unloading
    // and reloading a DSO discards that image's static, and the fresh image has
    // to resolve the same process-wide domain again.
    void *first = nullptr;
    {
        DsoProbe probe;
        if (!probe.open("runtime_dso_a", "a")) return;
        first = probe.domain();
        CHECK(first == host_domain);
        probe.lib.force_unload();
    }

    DsoProbe reloaded;
    if (!reloaded.open("runtime_dso_a", "a")) return;
    CHECK(reloaded.domain() == host_domain);
    CHECK(reloaded.domain() == first);
}
