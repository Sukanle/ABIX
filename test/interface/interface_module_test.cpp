/*
 * Copyright 2026 Sukanle(https://github.com/Sukanle)
 *
 * Licensed under the Apache License, Version 2.0.
 */
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

#include "SKL/ABIX/Error/Mapping.h"
#include "SKL/ABIX/Interface/Interface.h"
#include "SKL/ABIX/Runtime/ModuleId.h"

namespace {

using skl::abix::poly::abix_manifest_version;
using skl::abix::poly::acquire_lease;
using skl::abix::poly::bind_interface_raw;
using skl::abix::poly::interface_entry;
using skl::abix::poly::InterfaceId;
using skl::abix::poly::InterfaceManifestEntry;
using skl::abix::poly::InterfaceMethod;
using skl::abix::poly::InterfaceStatus;
using skl::abix::poly::invalid_module_instance;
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

    explicit Adder(uint32_t interface_version = 1, InterfaceId id = InterfaceId{0x11, 0x12}) {
        methods[0] = {
            {0xa1, 0x0},
            interface_entry(&obj_add), 0, 0
        };
        manifest.manifest_version = abix_manifest_version;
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
    static constexpr InterfaceId id{0x11, 0x12};
    static constexpr uint32_t version = 1;
    static constexpr skl::mics::util::array signatures = {
        skl::abix::poly::InterfaceMethodHash{0xa1, 0x0}
    };
};

struct WrongAdderContract {
    static constexpr InterfaceId id{0x11, 0x12};
    static constexpr uint32_t version = 1;
    static constexpr skl::mics::util::array signatures = {
        skl::abix::poly::InterfaceMethodHash{0xb2, 0x0}
    };
};


// The catalog never invents identity: a test load assigns an instance id the
// same way a real loader does before registering.
template<size_t ModuleCapacity, size_t InterfaceCapacity>
skl::abix::Status add_module(
    ModuleCatalog<ModuleCapacity, InterfaceCapacity> &catalog, ModuleControl &control, const ModuleManifest &manifest) {
    if (control.id == invalid_module_instance) control.id = skl::abix::poly::next_module_instance_id();
    return catalog.register_module(control, manifest);
}
}   // namespace

TEST_CASE("module manifest validation rejects malformed shapes") {
    Adder adder;
    REQUIRE(validate_manifest(&adder.manifest) == ManifestStatus::ok);
    REQUIRE(validate_manifest(nullptr) == ManifestStatus::null_manifest);

    ModuleManifest wrong_version = adder.manifest;
    wrong_version.manifest_version = abix_manifest_version + 1;
    REQUIRE(validate_manifest(&wrong_version) == ManifestStatus::unsupported_version);

    ModuleManifest null_interfaces = adder.manifest;
    null_interfaces.interfaces = nullptr;
    REQUIRE(validate_manifest(&null_interfaces) == ManifestStatus::invalid_interface);

    InterfaceManifestEntry bad_entry = adder.manifest.interfaces[0];
    bad_entry.interface_id = InterfaceId{};
    ModuleManifest zero_id = adder.manifest;
    zero_id.interfaces = &bad_entry;
    REQUIRE(validate_manifest(&zero_id) == ManifestStatus::invalid_interface);

    bad_entry = adder.manifest.interfaces[0];
    bad_entry.methods = nullptr;
    ModuleManifest null_methods = adder.manifest;
    null_methods.interfaces = &bad_entry;
    REQUIRE(validate_manifest(&null_methods) == ManifestStatus::invalid_interface);
}

TEST_CASE("the catalog rejects a control without a loader-assigned id") {
    ModuleCatalog<> registry;
    Adder adder;
    ModuleControl control;
    control.name = "unidentified";

    REQUIRE(registry.register_module(control, adder.manifest) == ModuleStatus::invalid_id);
    REQUIRE(registry.module_count() == 0);
}

TEST_CASE("a discovered module registers, dispatches and unloads") {
    ModuleCatalog<> registry;
    Adder adder;
    ModuleControl control;
    control.name = "adder";

    REQUIRE(add_module(registry, control, adder.manifest) == ModuleStatus::ok);
    REQUIRE(registry.module_count() == 1);
    REQUIRE(registry.interface_count() == 1);
    REQUIRE(control.id != 0);
    REQUIRE(module_state(control) == ModuleState::active);

    const auto *binding = registry.find_first(InterfaceId{0x11, 0x12}, 1);
    REQUIRE(binding != nullptr);
    REQUIRE(binding->module == control.id);
    REQUIRE(binding->method_count == 1);

    // Bind once with a lease, then call natively. The lease is scoped so the
    // module can be unloaded afterwards.
    {
        auto bound = bind_interface_raw(*binding, &adder.object);
        REQUIRE(bound.valid());
        const auto add = bound.ref.method<AddFn>(0);
        REQUIRE(add != nullptr);
        CHECK(add(bound.ref.object(), 5) == 15);
    }

    // Unload with no leases: bindings are gone and the instance is retired.
    REQUIRE(registry.unregister_module(control.id) == ModuleStatus::ok);
    REQUIRE(registry.find_first(InterfaceId{0x11, 0x12}) == nullptr);
    REQUIRE_FALSE(registry.registered(control.id));
    REQUIRE(module_state(control) == ModuleState::unloaded);
    REQUIRE(registry.unregister_module(control.id) == ModuleStatus::not_registered);
}

TEST_CASE("several modules may implement the same interface") {
    ModuleCatalog<> registry;
    Adder first;
    Adder second;
    ModuleControl a;
    ModuleControl b;
    a.name = "a";
    b.name = "b";

    REQUIRE(add_module(registry, a, first.manifest) == ModuleStatus::ok);
    REQUIRE(add_module(registry, b, second.manifest) == ModuleStatus::ok);
    REQUIRE(registry.module_count() == 2);
    REQUIRE(registry.interface_count() == 2);

    const skl::abix::poly::ModuleInterface *found[4];
    REQUIRE(registry.find_interface(InterfaceId{0x11, 0x12}, 1, found, 4) == 2);
    CHECK(found[0]->module != found[1]->module);
}

TEST_CASE("re-registration is idempotent and duplicates are rejected") {
    ModuleCatalog<> registry;
    Adder adder;
    ModuleControl control;
    control.name = "idem";
    REQUIRE(add_module(registry, control, adder.manifest) == ModuleStatus::ok);
    REQUIRE(add_module(registry, control, adder.manifest) == ModuleStatus::already_registered);
    REQUIRE(registry.module_count() == 1);
    REQUIRE(registry.interface_count() == 1);

    // A manifest advertising the same (id, version) twice is rejected.
    Adder duplicated;
    InterfaceManifestEntry two[2] = {duplicated.manifest.interfaces[0], duplicated.manifest.interfaces[0]};
    ModuleManifest double_manifest = duplicated.manifest;
    double_manifest.interface_count = 2;
    double_manifest.interfaces = two;
    ModuleControl other;
    other.name = "dup";
    REQUIRE(add_module(registry, other, double_manifest) == ModuleStatus::duplicate_interface);
}

TEST_CASE("interface versions coexist and resolve by version") {
    ModuleCatalog<> registry;
    Adder v1(1);
    Adder v2(2);
    ModuleControl a;
    ModuleControl b;
    a.name = "v1";
    b.name = "v2";
    REQUIRE(add_module(registry, a, v1.manifest) == ModuleStatus::ok);
    REQUIRE(add_module(registry, b, v2.manifest) == ModuleStatus::ok);

    REQUIRE(registry.find_first(InterfaceId{0x11, 0x12}, 1)->version == 1);
    REQUIRE(registry.find_first(InterfaceId{0x11, 0x12}, 2)->version == 2);
    // Version 0 selects the newest registered revision.
    REQUIRE(registry.find_first(InterfaceId{0x11, 0x12}, 0)->version == 2);
    REQUIRE(registry.find_first(InterfaceId{0x11, 0x12}, 3) == nullptr);
}

TEST_CASE("unload is refused while a lease is held, then completes") {
    ModuleCatalog<> registry;
    Adder adder;
    ModuleControl control;
    control.name = "leased";
    REQUIRE(add_module(registry, control, adder.manifest) == ModuleStatus::ok);
    const auto *binding = registry.find_first(InterfaceId{0x11, 0x12}, 1);
    REQUIRE(binding != nullptr);

    auto bound = bind_interface_raw(*binding, &adder.object);
    REQUIRE(bound.valid());
    // The module may not unload while the binding holds a lease.
    REQUIRE(registry.unregister_module(control.id) == ModuleStatus::busy);
    REQUIRE(module_state(control) == ModuleState::draining);
    // Draining refuses new leases, so a fresh binding cannot be made.
    auto refused = bind_interface_raw(*binding, &adder.object);
    REQUIRE_FALSE(refused.valid());

    bound.lease.release();
    REQUIRE(registry.unregister_module(control.id) == ModuleStatus::ok);
    REQUIRE(registry.find_first(InterfaceId{0x11, 0x12}) == nullptr);
}

TEST_CASE("error codes stay valid across module unload") {
    using namespace skl::abix;

    ModuleCatalog<> registry;
    Adder adder;
    ModuleControl control;
    control.name = "error-lifecycle";
    REQUIRE(add_module(registry, control, adder.manifest) == ModuleStatus::ok);
    const auto *binding = registry.find_first(InterfaceId{0x11, 0x12}, 1);
    REQUIRE(binding != nullptr);

    auto bound = bind_interface_raw(*binding, &adder.object);
    REQUIRE(bound.valid());

    const ErrorCode busy = to_error_code(ModuleStatus::busy);
    CHECK(busy.domain == module_domain);
    CHECK(busy.value == static_cast<int32_t>(ModuleStatus::busy));
    CHECK(is_canonical(busy));

    // The lease keeps the module alive and refuses the unload; the explicit
    // status maps to the same stable identity before and after the attempt.
    REQUIRE(registry.unregister_module(control.id) == ModuleStatus::busy);
    CHECK(to_error_code(ModuleStatus::busy).domain == busy.domain);
    CHECK(to_error_code(ModuleStatus::busy).value == busy.value);

    const auto add = bound.ref.method<AddFn>(0);
    REQUIRE(add != nullptr);
    CHECK(add(bound.ref.object(), 5) == 15);

    bound.lease.release();
    REQUIRE(registry.unregister_module(control.id) == ModuleStatus::ok);
    REQUIRE_FALSE(registry.registered(control.id));

    // A lease cannot be acquired after unload: the failure is closed, not a
    // dangling call into the retired module.
    CHECK_FALSE(try_acquire_lease(control));

    // The saved code never depended on the module and remains comparable.
    CHECK(busy.domain == module_domain);
    CHECK(busy.value == static_cast<int32_t>(ModuleStatus::busy));
    CHECK(is_canonical(busy));
    CHECK_FALSE(is_success(busy));
}

TEST_CASE("reloading the same module gets a fresh instance id") {
    ModuleCatalog<> registry;
    Adder adder;
    ModuleControl first;
    first.name = "reload";
    REQUIRE(add_module(registry, first, adder.manifest) == ModuleStatus::ok);
    const auto first_id = first.id;
    REQUIRE(registry.unregister_module(first_id) == ModuleStatus::ok);

    ModuleControl second;
    second.name = "reload";
    REQUIRE(add_module(registry, second, adder.manifest) == ModuleStatus::ok);
    // Same file, new load: never reuse the old identity, so a stale binding
    // can never be mistaken for a live one.
    REQUIRE(second.id != first_id);
    REQUIRE_FALSE(registry.registered(first_id));
}

// M3.5: the registry is a bind-time structure, so concurrent use serializes it
// externally (a caller mutex). The real concurrent surface is the ModuleControl
// lease protocol: many threads dispatch while modules register and unregister.
TEST_CASE("multithreaded register, dispatch and unregister stress") {
    constexpr int kWorkers = 4;
    constexpr int kRounds = 150;

    ModuleCatalog<16, 64> registry;
    std::mutex registry_mutex;

    std::vector<Adder> adders;
    adders.reserve(kWorkers);   // Adder's manifest points at its own members
    std::vector<InterfaceId> ids;
    for (int w = 0; w < kWorkers; ++w) {
        ids.push_back(InterfaceId{0x11, static_cast<uint64_t>(0x100 + w)});
        adders.emplace_back(1, ids.back());
    }
    std::atomic<uint64_t> dispatched{0};
    std::atomic<int> failures{0};

    std::vector<std::thread> threads;
    for (int w = 0; w < kWorkers; ++w) {
        threads.emplace_back([&, w] {
            for (int round = 0; round < kRounds; ++round) {
                ModuleControl control;   // fresh per load, like a real reload
                ModuleInstanceId id = invalid_module_instance;
                {
                    std::lock_guard<std::mutex> lock(registry_mutex);
                    if (add_module(registry, control, adders[w].manifest) != ModuleStatus::ok) {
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
                    unloaded = status == ModuleStatus::ok || status == ModuleStatus::not_registered;
                    if (!unloaded) std::this_thread::yield();
                }
                if (!unloaded) failures.fetch_add(1, std::memory_order_relaxed);
            }
        });
    }
    for (auto &thread : threads)
        thread.join();

    CHECK(failures.load() == 0);
    CHECK(dispatched.load() > 0);
    CHECK(registry.module_count() == 0);
    CHECK(registry.interface_count() == 0);
}

// M3.5: many threads race leases on one module while a driver unloads it. The
// unload must drain every in-flight lease (`busy` until then) and no lease may
// be granted once the module is draining.
TEST_CASE("concurrent leases contend with an unload") {
    constexpr int kWorkers = 4;

    ModuleCatalog<16, 64> registry;
    std::mutex registry_mutex;

    Adder adder;
    adder.object.base = 100;
    ModuleControl control;
    control.name = "shared";
    {
        std::lock_guard<std::mutex> lock(registry_mutex);
        REQUIRE(add_module(registry, control, adder.manifest) == ModuleStatus::ok);
    }
    const ModuleInstanceId id = control.id;
    ModuleInterface binding{};
    {
        std::lock_guard<std::mutex> lock(registry_mutex);
        const auto *b = registry.find_first(InterfaceId{0x11, 0x12});
        REQUIRE(b != nullptr);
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

    skl::abix::Status status = ModuleStatus::busy;
    for (int attempt = 0; attempt < 1'000'000 && status != ModuleStatus::ok; ++attempt) {
        {
            std::lock_guard<std::mutex> lock(registry_mutex);
            status = registry.unregister_module(id);
        }
        if (status != ModuleStatus::ok) std::this_thread::yield();
    }
    stop.store(true, std::memory_order_relaxed);
    for (auto &thread : threads)
        thread.join();

    REQUIRE(status == ModuleStatus::ok);
    CHECK(dispatched.load() > 0);
    CHECK(registry.module_count() == 0);
    CHECK(module_state(control) == ModuleState::unloaded);
}

TEST_CASE("checked binding rejects a signature mismatch") {
    ModuleCatalog<> registry;
    Adder adder;
    ModuleControl control;
    control.name = "checked-binding";
    REQUIRE(add_module(registry, control, adder.manifest) == ModuleStatus::ok);
    const auto *binding = registry.find_first(InterfaceId{0x11, 0x12}, 1);
    REQUIRE(binding != nullptr);

    auto good = skl::abix::poly::bind_interface<AdderContract>(*binding, &adder.object);
    REQUIRE(good.valid());
    CHECK(good.status == InterfaceStatus::ok);

    auto bad = skl::abix::poly::bind_interface<WrongAdderContract>(*binding, &adder.object);
    CHECK_FALSE(bad.valid());
    CHECK(bad.status == InterfaceStatus::signature_mismatch);

    // The rejected binding released its lease, so the module can unload once the
    // good binding lets go.
    good.lease.release();
    REQUIRE(registry.unregister_module(control.id) == ModuleStatus::ok);
}
