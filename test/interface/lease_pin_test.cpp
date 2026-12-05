/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */
#include "test_common.hpp"

#include "SKL/ABIX/Interface/Discovery.h"
#include "SKL/ABIX/Interface/ModuleCatalog.h"
#include "SKL/ABIX/Runtime/ModuleId.h"

#include <atomic>
#include <chrono>
#include <thread>

namespace {

bool g_pin_reentry_allowed = true;
bool g_unpin_reentry_allowed = true;

bool reentrant_pin(skl::abix::poly::ModuleControl &control) {
    g_pin_reentry_allowed = skl::abix::poly::try_acquire_lease(control);
    return true;
}

void reentrant_unpin(skl::abix::poly::ModuleControl &control) {
    g_unpin_reentry_allowed = skl::abix::poly::try_acquire_lease(control);
}

// A pin hook that blocks until the test releases it, so the 0 -> 1 transition
// can be observed while it is still running.
std::atomic<bool> g_pin_entered{false};
std::atomic<bool> g_pin_release{false};

bool blocking_pin(skl::abix::poly::ModuleControl &) {
    g_pin_entered.store(true, std::memory_order_release);
    while (!g_pin_release.load(std::memory_order_acquire))
        std::this_thread::yield();
    return true;
}

void noop_unpin(skl::abix::poly::ModuleControl &) {}

void reset_blocking_pin() {
    g_pin_entered.store(false, std::memory_order_release);
    g_pin_release.store(false, std::memory_order_release);
}

bool wait_for_pin_entry() {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (!g_pin_entered.load(std::memory_order_acquire)) {
        if (std::chrono::steady_clock::now() >= deadline) return false;
        std::this_thread::yield();
    }
    return true;
}

}   // namespace

TEST_CASE("lease.reentrant_acquire_during_pin_and_unpin_fails_closed", "[lease][pin][reentrancy]") {
    skl::abix::poly::ModuleControl control;
    control.name = "reentrant-pin";
    control.pin = &reentrant_pin;
    control.unpin = &reentrant_unpin;
    REQUIRE(skl::abix::poly::activate_module(control));

    auto lease = skl::abix::poly::acquire_lease(control);
    REQUIRE(lease.valid());
    CHECK_FALSE(g_pin_reentry_allowed);
    CHECK(g_unpin_reentry_allowed);   // still true until unpin runs

    lease.release();
    CHECK_FALSE(g_unpin_reentry_allowed);
    CHECK(skl::abix::poly::module_lease_count(control) == 0);
}

TEST_CASE("lease.wait_for_idle_waits_for_a_blocked_pin", "[lease][pin][wait]") {
    using namespace skl::abix::poly;
    reset_blocking_pin();

    ModuleControl control;
    control.name = "blocked-pin";
    control.pin = &blocking_pin;
    control.unpin = &noop_unpin;
    REQUIRE(activate_module(control));

    std::atomic<bool> acquired{true};
    std::thread acquirer([&] {
        const auto lease = acquire_lease(control);
        acquired.store(lease.valid(), std::memory_order_release);
    });

    REQUIRE(wait_for_pin_entry());
    // The pin hook holds no lease yet, so a lease-count-only check would call
    // the module idle while the loader hook is still running.
    CHECK(module_lease_count(control) == 0);
    CHECK_FALSE(module_is_idle(control));
    CHECK_FALSE(wait_for_idle(control, std::chrono::milliseconds(10)));
    CHECK_FALSE(wait_for_idle(control, 32U));   // spin fallback uses the same predicate

    REQUIRE(begin_unload(control));
    CHECK_FALSE(wait_for_idle(control, std::chrono::milliseconds(10)));

    g_pin_release.store(true, std::memory_order_release);
    acquirer.join();

    // Draining rejected the lease even though the pin itself succeeded.
    CHECK_FALSE(acquired.load(std::memory_order_acquire));
    CHECK(module_lease_count(control) == 0);
    CHECK(wait_for_idle(control, std::chrono::milliseconds(1'000)));
    CHECK(module_is_idle(control));

    mark_unloaded(control);
    CHECK(module_state(control) == ModuleState::unloaded);
}

TEST_CASE("lease.catalog_unregister_waits_for_a_blocked_pin", "[lease][pin][wait][catalog]") {
    using namespace skl::abix::poly;
    reset_blocking_pin();

    ModuleControl control;
    control.name = "catalog-blocked-pin";
    control.id = next_module_instance_id();
    control.pin = &blocking_pin;
    control.unpin = &noop_unpin;

    ModuleManifest manifest{};
    manifest.manifest_version = abix_manifest_version;
    manifest.interface_count = 0;

    ModuleCatalog<> catalog;
    REQUIRE(catalog.register_module(control, manifest) == ModuleStatus::ok);

    std::thread acquirer([&] { (void)try_acquire_lease(control); });
    REQUIRE(wait_for_pin_entry());

    // `ModuleCatalog::unregister_module` is the caller the state machine has to
    // protect: without the pin check it would see `leases == 0`, mark the
    // module unloaded and compact the catalog while the hook is still running.
    CHECK(catalog.unregister_module(control.id) == ModuleStatus::busy);
    CHECK(module_state(control) == ModuleState::draining);

    g_pin_release.store(true, std::memory_order_release);
    acquirer.join();

    CHECK(catalog.unregister_module(control.id) == ModuleStatus::ok);
    CHECK(module_state(control) == ModuleState::unloaded);
}

#if defined(__linux__)
#  include <dlfcn.h>
#  include <unistd.h>

#  include <filesystem>

TEST_CASE("lease.pin_keeps_the_loaded_mapping_after_file_replacement", "[lease][pin][dso]") {
    namespace fs = std::filesystem;
    const fs::path source = dll_path("math_dll");
    const fs::path replacement = dll_path("version_dll");
    if (!fs::exists(source) || !fs::exists(replacement)) {
        WARN("math_dll/version_dll are missing, skip the pin replacement test");
        return;
    }

    const fs::path dir = fs::temp_directory_path() / ("abix-pin-" + std::to_string(::getpid()));
    const fs::path probe = dir / ("libpin_probe" + source.extension().string());
    std::error_code ec;
    fs::create_directories(dir, ec);
    REQUIRE_FALSE(ec);
    fs::copy_file(source, probe, fs::copy_options::overwrite_existing, ec);
    REQUIRE_FALSE(ec);

    skl::abix::dll::Object lib;
    REQUIRE(lib.load(probe.c_str()));
    void *original_table = lib.find_symbol("abi_get_table");
    REQUIRE(original_table != nullptr);

    skl::abix::poly::ModuleControl control;
    control.name = "pin-probe";
    skl::abix::poly::bind_module_platform(control, lib);
    REQUIRE(skl::abix::poly::activate_module(control));

    // Atomically replace what the path resolves to while the original mapping
    // is still loaded. A path-based re-dlopen would now observe version_dll.
    fs::remove(probe, ec);
    REQUIRE_FALSE(ec);
    fs::copy_file(replacement, probe, fs::copy_options::overwrite_existing, ec);
    REQUIRE_FALSE(ec);

    {
        auto lease = skl::abix::poly::acquire_lease(control);
        REQUIRE(lease.valid());
        REQUIRE(control.pin_state != nullptr);
        CHECK(dlsym(control.pin_state, "abi_get_table") == original_table);
    }

    CHECK(lib.unload());
    fs::remove(probe, ec);
    fs::remove(dir, ec);
}

#else

TEST_CASE("lease.pin_keeps_the_loaded_mapping_after_file_replacement", "[lease][pin][dso]") {
    WARN("file-replacement pin validation is Linux-only");
}

#endif
