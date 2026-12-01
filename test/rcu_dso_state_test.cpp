/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */

// RT-01 regression: process-wide runtime state must not be duplicated per DSO.
//
// Both probe modules are built with CXX_VISIBILITY_PRESET=hidden (abi_add_dll),
// which is exactly the configuration that used to give each DSO its own
// Domain::instance() and its own module-id counter. The fix routes both through
// libabix-runtime's C ABI, so the addresses and the emitted ids agree.

#include "test_common.hpp"

namespace {

using DomainFn = void *(*)();
using NextIdFn = uint64_t (*)();

struct DsoProbe {
    skl::abix::dll::Object lib;
    DomainFn domain = nullptr;
    NextIdFn next_id = nullptr;

    bool open(const char *name, const char *domain_symbol, const char *id_symbol) {
        std::string reason;
        if (!load_plugin(lib, name, reason)) {
            WARN(reason);
            return false;
        }
        domain = reinterpret_cast<DomainFn>(lib.resolve(domain_symbol));
        next_id = reinterpret_cast<NextIdFn>(lib.resolve(id_symbol));
        REQUIRE(domain != nullptr);
        REQUIRE(next_id != nullptr);
        return true;
    }
};

}   // namespace

TEST_CASE("RT-01.hidden DSOs share the process runtime state", "[rcu][dso][runtime]") {
    DsoProbe a;
    DsoProbe b;
    if (!a.open("runtime_dso_a", "abix_test_runtime_domain_a", "abix_test_runtime_next_id_a")) return;
    if (!b.open("runtime_dso_b", "abix_test_runtime_domain_b", "abix_test_runtime_next_id_b")) return;

    // The host's own accessors must agree with both modules.
    void *host_domain = &skl::abix::rcu::Domain::instance();
    CHECK(a.domain() == host_domain);
    CHECK(b.domain() == host_domain);
    CHECK(a.domain() == b.domain());

    const uint64_t host_id = skl::abix::poly::next_module_instance_id();
    const uint64_t id_a = a.next_id();
    const uint64_t id_b = b.next_id();
    CHECK(host_id != id_a);
    CHECK(host_id != id_b);
    CHECK(id_a != id_b);

    // Ids are monotonic and never reused across DSOs: a second round must not
    // repeat an earlier value.
    const uint64_t host_id2 = skl::abix::poly::next_module_instance_id();
    const uint64_t id_a2 = a.next_id();
    CHECK(host_id2 > host_id);
    CHECK(id_a2 > id_a);
    CHECK(host_id2 != id_a2);
}
