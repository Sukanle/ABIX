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
#include "SKL/ABIX/CABI/OwnerLease.h"

export module skl.abix.test.interface_tests_lease_abi;

import std.compat;

import skl.abix.interface;
import skl.abix.error;

import mcpplibs.mtest;

using mcpplibs::mtest::expect;
using mcpplibs::mtest::fatal;
using mcpplibs::mtest::tag;
using mcpplibs::mtest::UTest;

using skl::abix::CALL_DOMAIN;
using skl::abix::INVALID_DOMAIN;
using skl::abix::MODULE_DOMAIN;

using skl::abix::poly::ModuleControl;
using skl::abix::poly::ModuleState;

using skl::abix::is_success;
using skl::abix::to_error_code;
using skl::abix::poly::activate_module;
using skl::abix::poly::begin_unload;
using skl::abix::poly::mark_unloaded;
using skl::abix::poly::module_lease_count;
using skl::abix::poly::module_state;
using skl::abix::poly::next_module_instance_id;
using skl::abix::poly::release_lease;
using skl::abix::poly::try_acquire_lease;
using skl::abix::poly::wait_for_idle;

// Test-only Host registry. Production ABIX does not provide this: the Host
// (AMC) owns the registry and implements the same function-table contract.
struct MockHost {
    std::mutex mutex;
    bool closing = false;
    bool destroyed = false;
    uint64_t next_token = 1;
    std::unordered_map<abix_module_instance, ModuleControl *> modules;
    std::unordered_map<abix_lease, ModuleControl *> leases;
};

MockHost *host_of(abix_lease_registry *registry) noexcept { return reinterpret_cast<MockHost *>(registry); }

abix_status mock_registry_create(void *context, abix_lease_registry **out_registry) {
    if (context == nullptr || out_registry == nullptr) return ABIX_ERROR_INVALID;
    *out_registry = reinterpret_cast<abix_lease_registry *>(context);
    return ABIX_SUCCESS;
}

abix_status mock_registry_destroy(void *context, abix_lease_registry *registry) {
    if (context == nullptr || registry == nullptr) return ABIX_ERROR_INVALID;
    MockHost &host = *host_of(registry);
    std::lock_guard<std::mutex> lock(host.mutex);
    if (host.destroyed) return ABIX_ERROR_INVALID;
    host.closing = true;
    if (!host.leases.empty()) return ABIX_ERROR_BUSY;
    host.destroyed = true;
    return ABIX_SUCCESS;
}

abix_status mock_acquire(
    void *context, abix_lease_registry *registry, abix_module_instance module, abix_lease *out_lease) {
    if (context == nullptr || registry == nullptr || out_lease == nullptr) return ABIX_ERROR_INVALID;
    *out_lease = ABIX_LEASE_INVALID;
    MockHost &host = *host_of(registry);
    std::lock_guard<std::mutex> lock(host.mutex);
    if (host.destroyed || host.closing) return ABIX_ERROR_UNLOADING;
    auto module_it = host.modules.find(module);
    if (module_it == host.modules.end()) return ABIX_ERROR_NOT_FOUND;
    ModuleControl &control = *module_it->second;
    if (!try_acquire_lease(control)) return ABIX_ERROR_UNLOADING;
    if (host.next_token == 0) {
        release_lease(control);
        return ABIX_ERROR_INVALID;
    }
    const abix_lease token = host.next_token;
    host.next_token = token == std::numeric_limits<uint64_t>::max() ? 0 : token + 1;
    host.leases.emplace(token, &control);
    *out_lease = token;
    return ABIX_SUCCESS;
}

void mock_release(void *context, abix_lease_registry *registry, abix_lease lease) {
    if (context == nullptr || registry == nullptr || lease == ABIX_LEASE_INVALID) return;
    MockHost &host = *host_of(registry);
    std::lock_guard<std::mutex> lock(host.mutex);
    auto it = host.leases.find(lease);
    if (it == host.leases.end()) return;
    ModuleControl *control = it->second;
    host.leases.erase(it);
    release_lease(*control);
}

abix_lease_api make_api(MockHost &host) {
    return abix_lease_api{
        ABIX_LEASE_API_VERSION,
        sizeof(abix_lease_api),
        &host,
        &mock_registry_create,
        &mock_registry_destroy,
        &mock_acquire,
        &mock_release,
    };
}

void make_active_control(MockHost &host, ModuleControl &control, const char *name) {
    control.name = name;
    control.id = next_module_instance_id();
    expect(fatal(static_cast<bool>(activate_module(control))));
    host.modules.emplace(control.id, &control);
}

UTest case_3406{"lease_abi.status_mapping_is_stable", tag{"[lease][abi]"}, [] {
                    expect(static_cast<bool>(is_success(ABIX_SUCCESS)));
                    expect(static_cast<bool>(!is_success(ABIX_ERROR_INVALID)));

                    expect(static_cast<bool>(to_error_code(ABIX_SUCCESS).domain == INVALID_DOMAIN));
                    expect(static_cast<bool>(to_error_code(ABIX_SUCCESS).value == 0));

                    expect(static_cast<bool>(to_error_code(ABIX_ERROR_INVALID).domain == CALL_DOMAIN));
                    expect(static_cast<bool>(to_error_code(ABIX_ERROR_INVALID).value == 7));
                    expect(static_cast<bool>(to_error_code(ABIX_ERROR_NOT_FOUND).domain == MODULE_DOMAIN));
                    expect(static_cast<bool>(to_error_code(ABIX_ERROR_NOT_FOUND).value == 7));
                    expect(static_cast<bool>(to_error_code(ABIX_ERROR_STALE_HANDLE).domain == CALL_DOMAIN));
                    expect(static_cast<bool>(to_error_code(ABIX_ERROR_STALE_HANDLE).value == 5));
                    expect(static_cast<bool>(to_error_code(ABIX_ERROR_BUSY).domain == MODULE_DOMAIN));
                    expect(static_cast<bool>(to_error_code(ABIX_ERROR_BUSY).value == 8));
                    expect(static_cast<bool>(to_error_code(ABIX_ERROR_UNLOADING).domain == CALL_DOMAIN));
                    expect(static_cast<bool>(to_error_code(ABIX_ERROR_UNLOADING).value == 9));

                    const abix_status unknown = static_cast<abix_status>(99);
                    expect(static_cast<bool>(to_error_code(unknown).domain == CALL_DOMAIN));
                    expect(static_cast<bool>(to_error_code(unknown).value == 99));
                    expect(static_cast<bool>(!is_success(unknown)));
                }};

UTest case_4547{
    "lease_abi.function_table_and_registry_lifecycle", tag{"[lease][abi]"}, [] {
        MockHost host;
        const abix_lease_api api = make_api(host);
        expect(static_cast<bool>(api.abi_version == ABIX_LEASE_API_VERSION));
        expect(static_cast<bool>(api.struct_size == sizeof(abix_lease_api)));
        expect(static_cast<bool>(api.acquire != nullptr));
        expect(static_cast<bool>(api.release != nullptr));

        abix_lease_registry *registry = nullptr;
        expect(fatal(static_cast<bool>(api.registry_create(api.host_context, &registry) == ABIX_SUCCESS)));
        expect(fatal(static_cast<bool>(registry != nullptr)));

        ModuleControl control;
        make_active_control(host, control, "lease-lifecycle");
        abix_lease lease = ABIX_LEASE_INVALID;
        expect(fatal(static_cast<bool>(api.acquire(api.host_context, registry, control.id, &lease) == ABIX_SUCCESS)));
        expect(static_cast<bool>(lease != ABIX_LEASE_INVALID));
        expect(static_cast<bool>(module_lease_count(control) == 1));

        // A live lease blocks registry destruction.
        expect(fatal(static_cast<bool>(api.registry_destroy(api.host_context, registry) == ABIX_ERROR_BUSY)));
        api.release(api.host_context, registry, lease);
        expect(static_cast<bool>(module_lease_count(control) == 0));
        expect(fatal(static_cast<bool>(api.registry_destroy(api.host_context, registry) == ABIX_SUCCESS)));
    }};

UTest case_5645{
    "lease_abi.acquire_release_and_duplicate_release", tag{"[lease][abi]"}, [] {
        MockHost host;
        const abix_lease_api api = make_api(host);
        abix_lease_registry *registry = nullptr;
        expect(fatal(static_cast<bool>(api.registry_create(api.host_context, &registry) == ABIX_SUCCESS)));

        ModuleControl control;
        make_active_control(host, control, "lease-token");
        abix_lease first = ABIX_LEASE_INVALID;
        expect(fatal(static_cast<bool>(api.acquire(api.host_context, registry, control.id, &first) == ABIX_SUCCESS)));
        expect(static_cast<bool>(module_lease_count(control) == 1));

        api.release(api.host_context, registry, first);
        expect(static_cast<bool>(module_lease_count(control) == 0));

        // Duplicate release is a no-op.
        api.release(api.host_context, registry, first);
        expect(static_cast<bool>(module_lease_count(control) == 0));

        // Tokens are not reused within a registry lifetime.
        abix_lease second = ABIX_LEASE_INVALID;
        expect(fatal(static_cast<bool>(api.acquire(api.host_context, registry, control.id, &second) == ABIX_SUCCESS)));
        expect(static_cast<bool>(second != ABIX_LEASE_INVALID));
        expect(static_cast<bool>(second != first));
        api.release(api.host_context, registry, second);
        expect(static_cast<bool>(module_lease_count(control) == 0));
    }};

UTest case_6771{
    "lease_abi.draining_blocks_new_leases_and_allows_destroy", tag{"[lease][abi]"}, [] {
        MockHost host;
        const abix_lease_api api = make_api(host);
        abix_lease_registry *registry = nullptr;
        expect(fatal(static_cast<bool>(api.registry_create(api.host_context, &registry) == ABIX_SUCCESS)));

        ModuleControl control;
        make_active_control(host, control, "lease-draining");
        abix_lease lease = ABIX_LEASE_INVALID;
        expect(fatal(static_cast<bool>(api.acquire(api.host_context, registry, control.id, &lease) == ABIX_SUCCESS)));

        expect(fatal(static_cast<bool>(begin_unload(control))));
        expect(static_cast<bool>(module_state(control) == ModuleState::DRAINING));

        abix_lease rejected = ABIX_LEASE_INVALID;
        expect(
            static_cast<bool>(api.acquire(api.host_context, registry, control.id, &rejected) == ABIX_ERROR_UNLOADING));
        expect(static_cast<bool>(rejected == ABIX_LEASE_INVALID));
        expect(static_cast<bool>(!(wait_for_idle(control))));

        // Draining does not block destroying an object / releasing its lease.
        api.release(api.host_context, registry, lease);
        expect(static_cast<bool>(module_lease_count(control) == 0));
        expect(static_cast<bool>(wait_for_idle(control)));
        mark_unloaded(control);
        expect(static_cast<bool>(module_state(control) == ModuleState::UNLOADED));
    }};

UTest case_8027{
    "lease_abi.two_registries_have_independent_tokens", tag{"[lease][abi]"}, [] {
        MockHost host_a;
        MockHost host_b;
        const abix_lease_api api_a = make_api(host_a);
        const abix_lease_api api_b = make_api(host_b);
        abix_lease_registry *registry_a = nullptr;
        abix_lease_registry *registry_b = nullptr;
        expect(fatal(static_cast<bool>(api_a.registry_create(api_a.host_context, &registry_a) == ABIX_SUCCESS)));
        expect(fatal(static_cast<bool>(api_b.registry_create(api_b.host_context, &registry_b) == ABIX_SUCCESS)));

        ModuleControl control_a;
        make_active_control(host_a, control_a, "lease-a");
        ModuleControl control_b;
        make_active_control(host_b, control_b, "lease-b");

        abix_lease token_a = ABIX_LEASE_INVALID;
        abix_lease token_b = ABIX_LEASE_INVALID;
        expect(fatal(
            static_cast<bool>(api_a.acquire(api_a.host_context, registry_a, control_a.id, &token_a) == ABIX_SUCCESS)));
        expect(fatal(
            static_cast<bool>(api_b.acquire(api_b.host_context, registry_b, control_b.id, &token_b) == ABIX_SUCCESS)));
        expect(static_cast<bool>(token_a == token_b));   // same numeric value, different registry namespaces

        api_a.release(api_a.host_context, registry_a, token_a);
        expect(static_cast<bool>(module_lease_count(control_a) == 0));
        expect(static_cast<bool>(module_lease_count(control_b) == 1));

        api_b.release(api_b.host_context, registry_b, token_b);
        expect(static_cast<bool>(module_lease_count(control_b) == 0));
    }};

UTest case_9327{
    "lease_abi.concurrent_duplicate_release_decrements_once", tag{"[lease][abi]"}, [] {
        MockHost host;
        const abix_lease_api api = make_api(host);
        abix_lease_registry *registry = nullptr;
        expect(fatal(static_cast<bool>(api.registry_create(api.host_context, &registry) == ABIX_SUCCESS)));

        ModuleControl control;
        make_active_control(host, control, "lease-race");
        abix_lease lease = ABIX_LEASE_INVALID;
        expect(fatal(static_cast<bool>(api.acquire(api.host_context, registry, control.id, &lease) == ABIX_SUCCESS)));
        expect(fatal(static_cast<bool>(module_lease_count(control) == 1)));

        std::vector<std::thread> threads;
        for (int i = 0; i < 8; ++i)
            threads.emplace_back([&] { api.release(api.host_context, registry, lease); });
        for (auto &thread : threads)
            thread.join();

        expect(static_cast<bool>(module_lease_count(control) == 0));
        api.release(api.host_context, registry, lease);
        expect(static_cast<bool>(module_lease_count(control) == 0));
    }};

UTest case_10225{
    "lease_abi.token_overflow_fails_closed", tag{"[lease][abi]"}, [] {
        MockHost host;
        const abix_lease_api api = make_api(host);
        abix_lease_registry *registry = nullptr;
        expect(fatal(static_cast<bool>(api.registry_create(api.host_context, &registry) == ABIX_SUCCESS)));

        ModuleControl control;
        make_active_control(host, control, "lease-overflow");
        host.next_token = std::numeric_limits<uint64_t>::max();

        abix_lease last = ABIX_LEASE_INVALID;
        expect(fatal(static_cast<bool>(api.acquire(api.host_context, registry, control.id, &last) == ABIX_SUCCESS)));
        expect(static_cast<bool>(last == std::numeric_limits<uint64_t>::max()));
        expect(static_cast<bool>(module_lease_count(control) == 1));

        abix_lease rejected = ABIX_LEASE_INVALID;
        expect(static_cast<bool>(api.acquire(api.host_context, registry, control.id, &rejected) == ABIX_ERROR_INVALID));
        expect(static_cast<bool>(rejected == ABIX_LEASE_INVALID));
        expect(static_cast<bool>(module_lease_count(control) == 1));

        api.release(api.host_context, registry, last);
        expect(static_cast<bool>(module_lease_count(control) == 0));
    }};

UTest case_11144{"lease.pin_failure_fails_acquire_and_fails_closed", tag{"[lease][pin]"}, [] {
                     static int pin_calls = 0;
                     static int unpin_calls = 0;

                     ModuleControl control;
                     control.name = "pin-failure";
                     expect(fatal(static_cast<bool>(activate_module(control))));
                     control.pin = [](ModuleControl &) {
                         ++pin_calls;
                         return false;
                     };
                     control.unpin = [](ModuleControl &) { ++unpin_calls; };

                     expect(static_cast<bool>(!(try_acquire_lease(control))));
                     expect(static_cast<bool>(module_lease_count(control) == 0));
                     // A failed pin is terminal for this load: later acquisitions fail closed
                     // instead of running without the OS-level reference.
                     expect(static_cast<bool>(!(try_acquire_lease(control))));
                     expect(static_cast<bool>(pin_calls == 1));
                     expect(static_cast<bool>(unpin_calls == 0));
                 }};

UTest case_11905{"lease.pin_and_unpin_run_once_across_many_leases", tag{"[lease][pin]"}, [] {
                     static int pin_calls = 0;
                     static int unpin_calls = 0;

                     ModuleControl control;
                     control.name = "pin-once";
                     expect(fatal(static_cast<bool>(activate_module(control))));
                     control.pin = [](ModuleControl &) {
                         ++pin_calls;
                         return true;
                     };
                     control.unpin = [](ModuleControl &) { ++unpin_calls; };

                     expect(fatal(static_cast<bool>(try_acquire_lease(control))));
                     expect(fatal(static_cast<bool>(try_acquire_lease(control))));
                     expect(fatal(static_cast<bool>(module_lease_count(control) == 2)));
                     expect(static_cast<bool>(pin_calls == 1));

                     expect(fatal(static_cast<bool>(release_lease(control))));
                     expect(static_cast<bool>(module_lease_count(control) == 1));
                     expect(static_cast<bool>(unpin_calls == 0));

                     expect(fatal(static_cast<bool>(release_lease(control))));
                     expect(static_cast<bool>(module_lease_count(control) == 0));
                     expect(static_cast<bool>(unpin_calls == 1));
                 }};

UTest case_12714{"lease.release_underflow_is_rejected", tag{"[lease][underflow]"}, [] {
                     ModuleControl control;
                     control.name = "lease-underflow";
                     expect(fatal(static_cast<bool>(activate_module(control))));

                     expect(static_cast<bool>(!(release_lease(control))));
                     expect(static_cast<bool>(module_lease_count(control) == 0));
                     expect(static_cast<bool>(!(release_lease(control))));
                     expect(static_cast<bool>(module_lease_count(control) == 0));
                 }};

UTest case_13104{"lease.wait_for_idle_uses_a_bounded_condition_wait", tag{"[lease][wait]"}, [] {
                     ModuleControl control;
                     control.name = "lease-wait";
                     expect(fatal(static_cast<bool>(activate_module(control))));
                     expect(fatal(static_cast<bool>(try_acquire_lease(control))));

                     const auto start = std::chrono::steady_clock::now();
                     expect(static_cast<bool>(!(wait_for_idle(control, std::chrono::milliseconds(5)))));
                     const auto elapsed = std::chrono::steady_clock::now() - start;
                     expect(static_cast<bool>(elapsed >= std::chrono::milliseconds(4)));

                     expect(fatal(static_cast<bool>(release_lease(control))));
                     expect(static_cast<bool>(wait_for_idle(control, std::chrono::milliseconds(1'000))));
                 }};
