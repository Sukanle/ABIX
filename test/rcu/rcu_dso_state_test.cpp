/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// Process-wide runtime state must not be duplicated per DSO.
//
// Both probe modules are built with CXX_VISIBILITY_PRESET=hidden (abi_add_dll),
// which is exactly the configuration that used to give each DSO its own
// Domain::instance(), module-id counter and last_error slot. The split runtime
// libraries export one owner of each state, so the addresses and the values
// agree across the host and both modules.

#include "test_common.hpp"

namespace {

using DomainFn = void *(*)();
using PoolFn = void *(*)();
using NextIdFn = uint64_t (*)();
using SetErrorFn = void (*)(int);
using GetErrorFn = int (*)();

struct DsoProbe {
    skl::abix::dll::Object lib;
    DomainFn domain = nullptr;
    PoolFn pool = nullptr;
    NextIdFn next_id = nullptr;
    SetErrorFn set_error = nullptr;
    GetErrorFn get_error = nullptr;

    bool open(const char *name, const char *suffix) {
        std::string reason;
        if (!load_plugin(lib, name, reason)) {
            WARN(reason);
            return false;
        }
        const std::string domain_symbol = std::string("abix_test_runtime_domain_") + suffix;
        const std::string pool_symbol = std::string("abix_test_runtime_pool_") + suffix;
        const std::string id_symbol = std::string("abix_test_runtime_next_id_") + suffix;
        const std::string set_error_symbol = std::string("abix_test_set_last_error_") + suffix;
        const std::string get_error_symbol = std::string("abix_test_get_last_error_") + suffix;

        domain = reinterpret_cast<DomainFn>(lib.resolve(domain_symbol.c_str()));
        pool = reinterpret_cast<PoolFn>(lib.resolve(pool_symbol.c_str()));
        next_id = reinterpret_cast<NextIdFn>(lib.resolve(id_symbol.c_str()));
        set_error = reinterpret_cast<SetErrorFn>(lib.resolve(set_error_symbol.c_str()));
        get_error = reinterpret_cast<GetErrorFn>(lib.resolve(get_error_symbol.c_str()));
        REQUIRE(domain != nullptr);
        REQUIRE(pool != nullptr);
        REQUIRE(next_id != nullptr);
        REQUIRE(set_error != nullptr);
        REQUIRE(get_error != nullptr);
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

    // Diagnostics: a value written through DSO A is visible through DSO B and
    // through the host on the same thread.
    a.set_error(static_cast<int>(skl::abix::dll::CallError::invalid));
    CHECK(b.get_error() == static_cast<int>(skl::abix::dll::CallError::invalid));
    CHECK(skl::abix::dll::last_error() == skl::abix::dll::CallError::invalid);

    b.set_error(static_cast<int>(skl::abix::dll::CallError::not_found));
    CHECK(a.get_error() == static_cast<int>(skl::abix::dll::CallError::not_found));
    CHECK(skl::abix::dll::last_error() == skl::abix::dll::CallError::not_found);
}
