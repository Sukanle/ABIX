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
#include <atomic>
#include <mutex>
#include <thread>
#include <vector>
#include "SKL/ABIX/Macros.h"
#include <cstddef>
#include <cstdio>
#include <cstdint>

export module skl.abix.test.interface_tests_module;

import std.compat;

import skl.abix.interface;
import skl.abix.conf;
import skl.abix.error;
import skl.mics.utils;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::ErrorCode;
using skl::abix::is_canonical;
using skl::abix::is_success;
using skl::abix::MODULE_DOMAIN;
using skl::abix::to_error_code;

namespace {

using skl::abix::MANIFEST_VERSION;
using skl::abix::poly::acquire_lease;
using skl::abix::poly::bind_interface_raw;
using skl::abix::poly::interface_entry;
using skl::abix::poly::InterfaceId;
using skl::abix::poly::InterfaceManifestEntry;
using skl::abix::poly::InterfaceMethod;
using skl::abix::poly::InterfaceStatus;
using skl::abix::poly::INVALID_MODULE_INSTANCE;
using skl::abix::poly::ManifestStatus;
using skl::abix::poly::module_state;
using skl::abix::poly::ModuleCatalog;
using skl::abix::poly::ModuleControl;
using skl::abix::poly::ModuleInstanceId;
using skl::abix::poly::ModuleInterface;
using skl::abix::poly::ModuleManifest;
using skl::abix::poly::ModuleState;
using skl::abix::poly::ModuleStatus;
using skl::abix::poly::try_acquire_lease;
using skl::abix::poly::validate_manifest;

// A provider object and its adapter. No vtable, never modified.
struct Obj {
    int base;
};
int obj_add(const void *self, int value) { return static_cast<const Obj *>(self)->base + value; }
using AddFn = int (*)(const void *, int);

struct Adder {
    Obj object{10};
    InterfaceMethod methods[1];
    ModuleManifest manifest;

    explicit Adder(uint32_t interface_version = 1, InterfaceId id = InterfaceId{0X11, 0X12}) {
        methods[0] = {
            {0XA1, 0X0},
            interface_entry(&obj_add), 0, 0
        };
        manifest.manifest_version = skl::abix::MANIFEST_VERSION;
        manifest.module_abi_version = 1;
        manifest.flags = 0;
        manifest.interface_count = 1;
        manifest.interfaces = entries;
        manifest.extension_count = 0;
        manifest.reserved = 0;
        manifest.extensions = nullptr;
        entries[0] = {id, interface_version, 0, methods, 1, 0};
    }

private:
    InterfaceManifestEntry entries[1]{};
};

struct AdderContract {
    static constexpr InterfaceId id{0X11, 0X12};
    static constexpr uint32_t version = 1;
    static constexpr skl::mics::utils::array signatures = {
        skl::abix::poly::InterfaceMethodHash{0XA1, 0X0}
    };
};

struct WrongAdderContract {
    static constexpr InterfaceId id{0X11, 0X12};
    static constexpr uint32_t version = 1;
    static constexpr skl::mics::utils::array signatures = {
        skl::abix::poly::InterfaceMethodHash{0XB2, 0X0}
    };
};


// The catalog never invents identity: a test load assigns an instance id the
// same way a real loader does before registering.
template<size_t ModuleCapacity, size_t InterfaceCapacity>
skl::abix::Status add_module(
    ModuleCatalog<ModuleCapacity, InterfaceCapacity> &catalog, ModuleControl &control, const ModuleManifest &manifest) {
    if (control.id == INVALID_MODULE_INSTANCE) control.id = skl::abix::poly::next_module_instance_id();
    return catalog.register_module(control, manifest);
}
}   // namespace

UTest case_2913{
    "module manifest validation rejects malformed shapes", tag{""}, [] {
        Adder adder;
        expect(fatal(static_cast<bool>(validate_manifest(&adder.manifest) == ManifestStatus::OK)));
        expect(fatal(static_cast<bool>(validate_manifest(nullptr) == ManifestStatus::NULL_MANIFEST)));

        ModuleManifest wrong_version = adder.manifest;
        wrong_version.manifest_version = skl::abix::MANIFEST_VERSION + 1;
        expect(fatal(static_cast<bool>(validate_manifest(&wrong_version) == ManifestStatus::UNSUPPORTED_VERSION)));

        ModuleManifest null_interfaces = adder.manifest;
        null_interfaces.interfaces = nullptr;
        expect(fatal(static_cast<bool>(validate_manifest(&null_interfaces) == ManifestStatus::INVALID_INTERFACE)));

        InterfaceManifestEntry bad_entry = adder.manifest.interfaces[0];
        bad_entry.interface_id = InterfaceId{};
        ModuleManifest zero_id = adder.manifest;
        zero_id.interfaces = &bad_entry;
        expect(fatal(static_cast<bool>(validate_manifest(&zero_id) == ManifestStatus::INVALID_INTERFACE)));

        bad_entry = adder.manifest.interfaces[0];
        bad_entry.methods = nullptr;
        ModuleManifest null_methods = adder.manifest;
        null_methods.interfaces = &bad_entry;
        expect(fatal(static_cast<bool>(validate_manifest(&null_methods) == ManifestStatus::INVALID_INTERFACE)));
    }};

UTest case_4062{
    "the catalog rejects a control without a loader-assigned id", tag{""}, [] {
        ModuleCatalog<> registry;
        Adder adder;
        ModuleControl control;
        control.name = "unidentified";

        expect(fatal(static_cast<bool>(registry.register_module(control, adder.manifest) == ModuleStatus::INVALID_ID)));
        expect(fatal(static_cast<bool>(registry.module_count() == 0)));
    }};

UTest case_4384{
    "a discovered module registers, dispatches and unloads", tag{""}, [] {
        ModuleCatalog<> registry;
        Adder adder;
        ModuleControl control;
        control.name = "adder";

        expect(fatal(static_cast<bool>(add_module(registry, control, adder.manifest) == ModuleStatus::OK)));
        expect(fatal(static_cast<bool>(registry.module_count() == 1)));
        expect(fatal(static_cast<bool>(registry.interface_count() == 1)));
        expect(fatal(static_cast<bool>(control.id != 0)));
        expect(fatal(static_cast<bool>(module_state(control) == ModuleState::ACTIVE)));

        const auto *binding = registry.find_first(InterfaceId{0X11, 0X12}, 1);
        expect(fatal(static_cast<bool>(binding != nullptr)));
        expect(fatal(static_cast<bool>(binding->module == control.id)));
        expect(fatal(static_cast<bool>(binding->method_count == 1)));

        // Bind once with a lease, then call natively. The lease is scoped so the
        // module can be unloaded afterwards.
        {
            auto bound = bind_interface_raw(*binding, &adder.object);
            expect(fatal(static_cast<bool>(bound.valid())));
            const auto add = bound.ref.method<AddFn>(0);
            expect(fatal(static_cast<bool>(add != nullptr)));
            expect(static_cast<bool>(add(bound.ref.object(), 5) == 15));
        }

        // Unload with no leases: bindings are gone and the instance is retired.
        expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::OK)));
        expect(fatal(static_cast<bool>(registry.find_first(InterfaceId{0X11, 0X12}) == nullptr)));
        expect(fatal(static_cast<bool>(!(registry.registered(control.id)))));
        expect(fatal(static_cast<bool>(module_state(control) == ModuleState::UNLOADED)));
        expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::NOT_REGISTERED)));
    }};

UTest case_5796{"several modules may implement the same interface", tag{""}, [] {
                    ModuleCatalog<> registry;
                    Adder first;
                    Adder second;
                    ModuleControl a;
                    ModuleControl b;
                    a.name = "a";
                    b.name = "b";

                    expect(fatal(static_cast<bool>(add_module(registry, a, first.manifest) == ModuleStatus::OK)));
                    expect(fatal(static_cast<bool>(add_module(registry, b, second.manifest) == ModuleStatus::OK)));
                    expect(fatal(static_cast<bool>(registry.module_count() == 2)));
                    expect(fatal(static_cast<bool>(registry.interface_count() == 2)));

                    const skl::abix::poly::ModuleInterface *found[4];
                    expect(
                        fatal(static_cast<bool>(registry.find_interface(InterfaceId{0X11, 0X12}, 1, found, 4) == 2)));
                    expect(static_cast<bool>(found[0]->module != found[1]->module));
                }};

UTest case_6430{
    "re-registration is idempotent and duplicates are rejected", tag{""}, [] {
        ModuleCatalog<> registry;
        Adder adder;
        ModuleControl control;
        control.name = "idem";
        expect(fatal(static_cast<bool>(add_module(registry, control, adder.manifest) == ModuleStatus::OK)));
        expect(fatal(
            static_cast<bool>(add_module(registry, control, adder.manifest) == ModuleStatus::ALREADY_REGISTERED)));
        expect(fatal(static_cast<bool>(registry.module_count() == 1)));
        expect(fatal(static_cast<bool>(registry.interface_count() == 1)));

        // A manifest advertising the same (id, version) twice is rejected.
        Adder duplicated;
        InterfaceManifestEntry two[2] = {duplicated.manifest.interfaces[0], duplicated.manifest.interfaces[0]};
        ModuleManifest double_manifest = duplicated.manifest;
        double_manifest.interface_count = 2;
        double_manifest.interfaces = two;
        ModuleControl other;
        other.name = "dup";
        expect(fatal(
            static_cast<bool>(add_module(registry, other, double_manifest) == ModuleStatus::DUPLICATE_INTERFACE)));
    }};

UTest case_7357{"interface versions coexist and resolve by version", tag{""}, [] {
                    ModuleCatalog<> registry;
                    Adder v1(1);
                    Adder v2(2);
                    ModuleControl a;
                    ModuleControl b;
                    a.name = "v1";
                    b.name = "v2";
                    expect(fatal(static_cast<bool>(add_module(registry, a, v1.manifest) == ModuleStatus::OK)));
                    expect(fatal(static_cast<bool>(add_module(registry, b, v2.manifest) == ModuleStatus::OK)));

                    expect(fatal(static_cast<bool>(registry.find_first(InterfaceId{0X11, 0X12}, 1)->version == 1)));
                    expect(fatal(static_cast<bool>(registry.find_first(InterfaceId{0X11, 0X12}, 2)->version == 2)));
                    // Version 0 selects the newest registered revision.
                    expect(fatal(static_cast<bool>(registry.find_first(InterfaceId{0X11, 0X12}, 0)->version == 2)));
                    expect(fatal(static_cast<bool>(registry.find_first(InterfaceId{0X11, 0X12}, 3) == nullptr)));
                }};

UTest case_8070{"unload is refused while a lease is held, then completes", tag{""}, [] {
                    ModuleCatalog<> registry;
                    Adder adder;
                    ModuleControl control;
                    control.name = "leased";
                    expect(fatal(static_cast<bool>(add_module(registry, control, adder.manifest) == ModuleStatus::OK)));
                    const auto *binding = registry.find_first(InterfaceId{0X11, 0X12}, 1);
                    expect(fatal(static_cast<bool>(binding != nullptr)));

                    auto bound = bind_interface_raw(*binding, &adder.object);
                    expect(fatal(static_cast<bool>(bound.valid())));
                    // The module may not unload while the binding holds a lease.
                    expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::BUSY)));
                    expect(fatal(static_cast<bool>(module_state(control) == ModuleState::DRAINING)));
                    // Draining refuses new leases, so a fresh binding cannot be made.
                    auto refused = bind_interface_raw(*binding, &adder.object);
                    expect(fatal(static_cast<bool>(!(refused.valid()))));

                    bound.lease.release();
                    expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::OK)));
                    expect(fatal(static_cast<bool>(registry.find_first(InterfaceId{0X11, 0X12}) == nullptr)));
                }};

UTest case_9070{"error codes stay valid across module unload", tag{""}, [] {
                    ModuleCatalog<> registry;
                    Adder adder;
                    ModuleControl control;
                    control.name = "error-lifecycle";
                    expect(fatal(static_cast<bool>(add_module(registry, control, adder.manifest) == ModuleStatus::OK)));
                    const auto *binding = registry.find_first(InterfaceId{0X11, 0X12}, 1);
                    expect(fatal(static_cast<bool>(binding != nullptr)));

                    auto bound = bind_interface_raw(*binding, &adder.object);
                    expect(fatal(static_cast<bool>(bound.valid())));

                    const ErrorCode busy = to_error_code(ModuleStatus::BUSY);
                    expect(static_cast<bool>(busy.domain == MODULE_DOMAIN));
                    expect(static_cast<bool>(busy.value == static_cast<int32_t>(ModuleStatus::BUSY)));
                    expect(static_cast<bool>(is_canonical(busy)));

                    // The lease keeps the module alive and refuses the unload; the explicit
                    // status maps to the same stable identity before and after the attempt.
                    expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::BUSY)));
                    expect(static_cast<bool>(to_error_code(ModuleStatus::BUSY).domain == busy.domain));
                    expect(static_cast<bool>(to_error_code(ModuleStatus::BUSY).value == busy.value));

                    const auto add = bound.ref.method<AddFn>(0);
                    expect(fatal(static_cast<bool>(add != nullptr)));
                    expect(static_cast<bool>(add(bound.ref.object(), 5) == 15));

                    bound.lease.release();
                    expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::OK)));
                    expect(fatal(static_cast<bool>(!(registry.registered(control.id)))));

                    // A lease cannot be acquired after unload: the failure is closed, not a
                    // dangling call into the retired module.
                    expect(static_cast<bool>(!(try_acquire_lease(control))));

                    // The saved code never depended on the module and remains comparable.
                    expect(static_cast<bool>(busy.domain == MODULE_DOMAIN));
                    expect(static_cast<bool>(busy.value == static_cast<int32_t>(ModuleStatus::BUSY)));
                    expect(static_cast<bool>(is_canonical(busy)));
                    expect(static_cast<bool>(!(is_success(busy))));
                }};

UTest case_10817{"reloading the same module gets a fresh instance id", tag{""}, [] {
                     ModuleCatalog<> registry;
                     Adder adder;
                     ModuleControl first;
                     first.name = "reload";
                     expect(fatal(static_cast<bool>(add_module(registry, first, adder.manifest) == ModuleStatus::OK)));
                     const auto first_id = first.id;
                     expect(fatal(static_cast<bool>(registry.unregister_module(first_id) == ModuleStatus::OK)));

                     ModuleControl second;
                     second.name = "reload";
                     expect(fatal(static_cast<bool>(add_module(registry, second, adder.manifest) == ModuleStatus::OK)));
                     // Same file, new load: never reuse the old identity, so a stale binding
                     // can never be mistaken for a live one.
                     expect(fatal(static_cast<bool>(second.id != first_id)));
                     expect(fatal(static_cast<bool>(!(registry.registered(first_id)))));
                 }};

// M3.5: the registry is a bind-time structure, so concurrent use serializes it
// externally (a caller mutex). The real concurrent surface is the ModuleControl
// lease protocol: many threads dispatch while modules register and unregister.
UTest case_11753{"multithreaded register, dispatch and unregister stress", tag{""}, [] {
                     constexpr int kWorkers = 4;
                     constexpr int kRounds = 150;

                     ModuleCatalog<16, 64> registry;
                     std::mutex registry_mutex;

                     std::vector<Adder> adders;
                     adders.reserve(kWorkers);   // Adder's manifest points at its own members
                     std::vector<InterfaceId> ids;
                     for (int w = 0; w < kWorkers; ++w) {
                         ids.push_back(InterfaceId{0X11, static_cast<uint64_t>(0X100 + w)});
                         adders.emplace_back(1, ids.back());
                     }
                     std::atomic<uint64_t> dispatched{0};
                     std::atomic<int> failures{0};

                     std::vector<std::thread> threads;
                     for (int w = 0; w < kWorkers; ++w) {
                         threads.emplace_back([&, w] {
                             for (int round = 0; round < kRounds; ++round) {
                                 ModuleControl control;   // fresh per load, like a real reload
                                 ModuleInstanceId id = INVALID_MODULE_INSTANCE;
                                 {
                                     std::lock_guard<std::mutex> lock(registry_mutex);
                                     if (add_module(registry, control, adders[w].manifest) != ModuleStatus::OK) {
                                         failures.fetch_add(1, std::memory_order_relaxed);
                                         continue;
                                     }
                                     id = control.id;
                                 }
                                 for (int attempt = 0; attempt < 4; ++attempt) {
                                     ModuleInterface binding{};
                                     bool found = false;
                                     {
                                         std::lock_guard<std::mutex> lock(registry_mutex);
                                         // Copy out: the interface array compacts on unregister, so
                                         // a pointer into it must not escape the lock.
                                         if (const auto *b = registry.find_first(ids[w])) {
                                             binding = *b;
                                             found = true;
                                         }
                                     }
                                     if (!found) break;
                                     auto bound = bind_interface_raw(binding, &adders[w].object);
                                     if (!bound.valid()) continue;   // the module went draining
                                     const auto add = bound.ref.method<AddFn>(0);
                                     if (add != nullptr && add(bound.ref.object(), 5) == adders[w].object.base + 5)
                                         dispatched.fetch_add(1, std::memory_order_relaxed);
                                 }
                                 bool unloaded = false;
                                 for (int attempt = 0; attempt < 1'000'000 && !unloaded; ++attempt) {
                                     skl::abix::Status status;
                                     {
                                         std::lock_guard<std::mutex> lock(registry_mutex);
                                         status = registry.unregister_module(id);
                                     }
                                     unloaded = status == ModuleStatus::OK || status == ModuleStatus::NOT_REGISTERED;
                                     if (!unloaded) std::this_thread::yield();
                                 }
                                 if (!unloaded) failures.fetch_add(1, std::memory_order_relaxed);
                             }
                         });
                     }
                     for (auto &thread : threads)
                         thread.join();

                     expect(static_cast<bool>(failures.load() == 0));
                     expect(static_cast<bool>(dispatched.load() > 0));
                     expect(static_cast<bool>(registry.module_count() == 0));
                     expect(static_cast<bool>(registry.interface_count() == 0));
                 }};

// M3.5: many threads race leases on one module while a driver unloads it. The
// unload must drain every in-flight lease (`busy` until then) and no lease may
// be granted once the module is draining.
UTest case_15160{
    "concurrent leases contend with an unload", tag{""}, [] {
        constexpr int kWorkers = 4;

        ModuleCatalog<16, 64> registry;
        std::mutex registry_mutex;

        Adder adder;
        adder.object.base = 100;
        ModuleControl control;
        control.name = "shared";
        {
            std::lock_guard<std::mutex> lock(registry_mutex);
            expect(fatal(static_cast<bool>(add_module(registry, control, adder.manifest) == ModuleStatus::OK)));
        }
        const ModuleInstanceId id = control.id;
        ModuleInterface binding{};
        {
            std::lock_guard<std::mutex> lock(registry_mutex);
            const auto *b = registry.find_first(InterfaceId{0X11, 0X12});
            expect(fatal(static_cast<bool>(b != nullptr)));
            binding = *b;
        }

        std::atomic<bool> stop{false};
        std::atomic<uint64_t> dispatched{0};
        std::atomic<uint64_t> refused{0};
        std::vector<std::thread> threads;
        for (int w = 0; w < kWorkers; ++w) {
            threads.emplace_back([&] {
                while (!stop.load(std::memory_order_relaxed)) {
                    auto bound = bind_interface_raw(binding, &adder.object);
                    if (!bound.valid()) {
                        refused.fetch_add(1, std::memory_order_relaxed);
                        std::this_thread::yield();
                        continue;
                    }
                    const auto add = bound.ref.method<AddFn>(0);
                    if (add != nullptr && add(bound.ref.object(), 5) == 105)
                        dispatched.fetch_add(1, std::memory_order_relaxed);
                }
            });
        }

        // Let the workers dispatch at least once so the unload races real leases.
        for (int spin = 0; spin < 1'000'000 && dispatched.load() == 0; ++spin)
            std::this_thread::yield();

        skl::abix::Status status = ModuleStatus::BUSY;
        for (int attempt = 0; attempt < 1'000'000 && status != ModuleStatus::OK; ++attempt) {
            {
                std::lock_guard<std::mutex> lock(registry_mutex);
                status = registry.unregister_module(id);
            }
            if (status != ModuleStatus::OK) std::this_thread::yield();
        }
        stop.store(true, std::memory_order_relaxed);
        for (auto &thread : threads)
            thread.join();

        expect(fatal(static_cast<bool>(status == ModuleStatus::OK)));
        expect(static_cast<bool>(dispatched.load() > 0));
        expect(static_cast<bool>(registry.module_count() == 0));
        expect(static_cast<bool>(module_state(control) == ModuleState::UNLOADED));
    }};

UTest case_17467{"checked binding rejects a signature mismatch", tag{""}, [] {
                     ModuleCatalog<> registry;
                     Adder adder;
                     ModuleControl control;
                     control.name = "checked-binding";
                     expect(
                         fatal(static_cast<bool>(add_module(registry, control, adder.manifest) == ModuleStatus::OK)));
                     const auto *binding = registry.find_first(InterfaceId{0X11, 0X12}, 1);
                     expect(fatal(static_cast<bool>(binding != nullptr)));

                     auto good = skl::abix::poly::bind_interface<AdderContract>(*binding, &adder.object);
                     expect(fatal(static_cast<bool>(good.valid())));
                     expect(static_cast<bool>(good.status == InterfaceStatus::OK));

                     auto bad = skl::abix::poly::bind_interface<WrongAdderContract>(*binding, &adder.object);
                     expect(static_cast<bool>(!(bad.valid())));
                     expect(static_cast<bool>(bad.status == InterfaceStatus::SIGNATURE_MISMATCH));

                     // The rejected binding released its lease, so the module can unload once the
                     // good binding lets go.
                     good.lease.release();
                     expect(fatal(static_cast<bool>(registry.unregister_module(control.id) == ModuleStatus::OK)));
                 }};
