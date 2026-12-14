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
#include <dlfcn.h>
#include <unistd.h>

export module skl.abix.test.interface_tests_lease_pin;

import std.compat;

import skl.abix.interface;
import skl.abix.conf;
import skl.abix.error;
import skl.abix.dll;

import abix.test.support;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using abix::test::dll_path;

using skl::abix::MANIFEST_VERSION;

using skl::abix::dll::Object;
using skl::abix::poly::ModuleCatalog;
using skl::abix::poly::ModuleControl;
using skl::abix::poly::ModuleManifest;
using skl::abix::poly::ModuleState;
using skl::abix::poly::ModuleStatus;

using skl::abix::poly::acquire_lease;
using skl::abix::poly::activate_module;
using skl::abix::poly::bind_module_platform;
using skl::abix::poly::module_lease_count;
using skl::abix::poly::next_module_instance_id;
using skl::abix::poly::try_acquire_lease;

bool g_pin_reentry_allowed = true;
bool g_unpin_reentry_allowed = true;

bool reentrant_pin(ModuleControl &control) {
    g_pin_reentry_allowed = try_acquire_lease(control);
    return true;
}

void reentrant_unpin(ModuleControl &control) { g_unpin_reentry_allowed = try_acquire_lease(control); }

// A pin hook that blocks until the test releases it, so the 0 -> 1 transition
// can be observed while it is still running.
std::atomic<bool> g_pin_entered{false};
std::atomic<bool> g_pin_release{false};

bool blocking_pin(ModuleControl &) {
    g_pin_entered.store(true, std::memory_order_release);
    while (!g_pin_release.load(std::memory_order_acquire))
        std::this_thread::yield();
    return true;
}

void noop_unpin(ModuleControl &) {}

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

UTest case_1462{"lease.reentrant_acquire_during_pin_and_unpin_fails_closed", tag{"[lease][pin][reentrancy]"}, [] {
                    ModuleControl control;
                    control.name = "reentrant-pin";
                    control.pin = &reentrant_pin;
                    control.unpin = &reentrant_unpin;
                    expect(fatal(static_cast<bool>(activate_module(control))));

                    auto lease = acquire_lease(control);
                    expect(fatal(static_cast<bool>(lease.valid())));
                    expect(static_cast<bool>(!(g_pin_reentry_allowed)));
                    expect(static_cast<bool>(g_unpin_reentry_allowed));   // still true until unpin runs

                    lease.release();
                    expect(static_cast<bool>(!(g_unpin_reentry_allowed)));
                    expect(static_cast<bool>(module_lease_count(control) == 0));
                }};

UTest case_2096{"lease.wait_for_idle_waits_for_a_blocked_pin", tag{"[lease][pin][wait]"}, [] {
                    reset_blocking_pin();

                    ModuleControl control;
                    control.name = "blocked-pin";
                    control.pin = &blocking_pin;
                    control.unpin = &noop_unpin;
                    expect(fatal(static_cast<bool>(activate_module(control))));

                    std::atomic<bool> acquired{true};
                    std::thread acquirer([&] {
                        const auto lease = acquire_lease(control);
                        acquired.store(lease.valid(), std::memory_order_release);
                    });

                    expect(fatal(static_cast<bool>(wait_for_pin_entry())));
                    // The pin hook holds no lease yet, so a lease-count-only check would call
                    // the module idle while the loader hook is still running.
                    expect(static_cast<bool>(module_lease_count(control) == 0));
                    expect(static_cast<bool>(!(module_is_idle(control))));
                    expect(static_cast<bool>(!(wait_for_idle(control, std::chrono::milliseconds(10)))));
                    expect(
                        static_cast<bool>(!(wait_for_idle(control, 32U))));   // spin fallback uses the same predicate

                    expect(fatal(static_cast<bool>(begin_unload(control))));
                    expect(static_cast<bool>(!(wait_for_idle(control, std::chrono::milliseconds(10)))));

                    g_pin_release.store(true, std::memory_order_release);
                    acquirer.join();

                    // Draining rejected the lease even though the pin itself succeeded.
                    expect(static_cast<bool>(!(acquired.load(std::memory_order_acquire))));
                    expect(static_cast<bool>(module_lease_count(control) == 0));
                    expect(static_cast<bool>(wait_for_idle(control, std::chrono::milliseconds(1'000))));
                    expect(static_cast<bool>(module_is_idle(control)));

                    mark_unloaded(control);
                    expect(static_cast<bool>(module_state(control) == ModuleState::UNLOADED));
                }};

UTest case_3591{"lease.catalog_unregister_waits_for_a_blocked_pin", tag{"[lease][pin][wait][catalog]"}, [] {
                    reset_blocking_pin();

                    ModuleControl control;
                    control.name = "catalog-blocked-pin";
                    control.id = next_module_instance_id();
                    control.pin = &blocking_pin;
                    control.unpin = &noop_unpin;

                    ModuleManifest manifest{};
                    manifest.manifest_version = MANIFEST_VERSION;
                    manifest.interface_count = 0;

                    ModuleCatalog<> catalog;
                    expect(fatal(static_cast<bool>(catalog.register_module(control, manifest) == ModuleStatus::OK)));

                    std::thread acquirer([&] { (void)try_acquire_lease(control); });
                    expect(fatal(static_cast<bool>(wait_for_pin_entry())));

                    // `ModuleCatalog::unregister_module` is the caller the state machine has to
                    // protect: without the pin check it would see `leases == 0`, mark the
                    // module unloaded and compact the catalog while the hook is still running.
                    expect(static_cast<bool>(catalog.unregister_module(control.id) == ModuleStatus::BUSY));
                    expect(static_cast<bool>(module_state(control) == ModuleState::DRAINING));

                    g_pin_release.store(true, std::memory_order_release);
                    acquirer.join();

                    expect(static_cast<bool>(catalog.unregister_module(control.id) == ModuleStatus::OK));
                    expect(static_cast<bool>(module_state(control) == ModuleState::UNLOADED));
                }};

#if defined(__linux__)

UTest case_4868{"lease.pin_keeps_the_loaded_mapping_after_file_replacement", tag{"[lease][pin][dso]"}, [] {
                    namespace fs = std::filesystem;
                    const fs::path source = dll_path("math_dll");
                    const fs::path replacement = dll_path("version_dll");
                    if (!fs::exists(source) || !fs::exists(replacement)) {
                        (void)0 /* WARN: "math_dll/version_dll are missing, skip the pin replacement test" */;
                        return;
                    }

                    const fs::path dir = fs::temp_directory_path() / ("abix-pin-" + std::to_string(::getpid()));
                    const fs::path probe = dir / ("libpin_probe" + source.extension().string());
                    std::error_code ec;
                    fs::create_directories(dir, ec);
                    expect(fatal(static_cast<bool>(!(ec))));
                    fs::copy_file(source, probe, fs::copy_options::overwrite_existing, ec);
                    expect(fatal(static_cast<bool>(!(ec))));
                    for (const auto &entry : fs::directory_iterator(source.parent_path(), ec)) {
                        if (!entry.is_regular_file() || entry.path().extension() != source.extension()) continue;
                        fs::copy_file(
                            entry.path(), dir / entry.path().filename(), fs::copy_options::overwrite_existing, ec);
                        expect(fatal(static_cast<bool>(!(ec))));
                    }

                    Object lib;
                    expect(fatal(static_cast<bool>(lib.load(probe.c_str()))));
                    void *original_table = lib.find_symbol("abi_get_table");
                    expect(fatal(static_cast<bool>(original_table != nullptr)));

                    ModuleControl control;
                    control.name = "pin-probe";
                    bind_module_platform(control, lib);
                    expect(fatal(static_cast<bool>(activate_module(control))));

                    // Atomically replace what the path resolves to while the original mapping
                    // is still loaded. A path-based re-dlopen would now observe version_dll.
                    fs::remove(probe, ec);
                    expect(fatal(static_cast<bool>(!(ec))));
                    fs::copy_file(replacement, probe, fs::copy_options::overwrite_existing, ec);
                    expect(fatal(static_cast<bool>(!(ec))));

                    {
                        auto lease = acquire_lease(control);
                        expect(fatal(static_cast<bool>(lease.valid())));
                        expect(fatal(static_cast<bool>(control.pin_state != nullptr)));
                        expect(static_cast<bool>(dlsym(control.pin_state, "abi_get_table") == original_table));
                    }

                    expect(static_cast<bool>(lib.unload()));
                    fs::remove(probe, ec);
                    fs::remove(dir, ec);
                }};

#else

UTest case_6622{"lease.pin_keeps_the_loaded_mapping_after_file_replacement", tag{"[lease][pin][dso]"},
    [] { (void)0 /* WARN: "file-replacement pin validation is Linux-only" */; }};

#endif
