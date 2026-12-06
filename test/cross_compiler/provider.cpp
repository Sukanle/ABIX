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

// Provider half of the cross-compiler acceptance fixture.
//
// This DSO is compiled by one toolchain and loaded by a host compiled with
// another. It exports only C symbols:
//
//   abix_module_query      the fixed interface manifest entry
//   abix_cross_instance    the provider's opaque object handle
//   abix_cross_probe              runtime/layout facts plus an allocator hand-off
//
// The adapter table is the provider's own; the host calls through the raw
// function pointer with the signature the manifest advertises.

#include "SKL/ABIX/Interface/Module.h"
#include "SKL/ABIX/Interface/OwnerLease.h"
#include "SKL/ABIX/RCU/Domain.h"
#include "SKL/ABIX/CABI/Runtime.h"
#include "SKL/ABIX/CABI/Allocator.h"
#include "SKL/ABIX/Util/Config.h"

#include "cross_probe.h"

#include <stddef.h>
#include <string.h>

namespace {

using skl::abix::poly::InterfaceId;
using skl::abix::poly::InterfaceManifestEntry;
using skl::abix::poly::InterfaceMethod;
using skl::abix::poly::ModuleManifest;

struct Counter {
    int32_t base;
};

Counter g_counter{ABIX_CROSS_ADD_BASE};

// Plain C++ linkage would be fine inside the provider, but the host only sees
// the entry as a uintptr_t and calls it with a C signature.
int32_t counter_add(const void *self, int32_t value) { return static_cast<const Counter *>(self)->base + value; }

const InterfaceMethod g_methods[] = {
    {{ABIX_CROSS_METHOD_SIG_LO, ABIX_CROSS_METHOD_SIG_HI}, skl::abix::poly::interface_entry(&counter_add), 0, 0},
};

const InterfaceManifestEntry g_interfaces[] = {
    {InterfaceId{ABIX_CROSS_IFACE_LO, ABIX_CROSS_IFACE_HI}, ABIX_CROSS_IFACE_VERSION, 0, g_methods, 1, 0},
};

const ModuleManifest g_manifest = {
    skl::abix::poly::abix_manifest_version,
    1,
    0,
    1,
    g_interfaces,
    0,
    0,
    nullptr,
};

abix_cross_layout observed_layout() {
    abix_cross_layout layout{};
    layout.probe_size = static_cast<uint32_t>(sizeof(abix_cross_probe_record));
    layout.owner_handle_size = static_cast<uint32_t>(sizeof(abix_owner_handle));
    layout.owner_handle_destroy_offset = static_cast<uint32_t>(offsetof(abix_owner_handle, destroy));
    layout.owner_handle_module_instance_offset = static_cast<uint32_t>(offsetof(abix_owner_handle, module_instance));
    layout.module_manifest_size = static_cast<uint32_t>(sizeof(ModuleManifest));
    layout.interface_manifest_entry_size = static_cast<uint32_t>(sizeof(InterfaceManifestEntry));
    layout.interface_method_size = static_cast<uint32_t>(sizeof(InterfaceMethod));
    layout.rcu_layout_size = static_cast<uint32_t>(sizeof(abix_rcu_layout));
    layout.domain_size = static_cast<uint32_t>(sizeof(skl::abix::rcu::Domain));
    layout.domain_align = static_cast<uint32_t>(alignof(skl::abix::rcu::Domain));
    layout.lockguard_size = static_cast<uint32_t>(sizeof(skl::abix::rcu::LockGuard));
    layout.domain_api_size = static_cast<uint32_t>(sizeof(abix_domain_api));
    return layout;
}

}   // namespace

SKL_ABIX_DEFINE_MODULE_QUERY(&g_manifest)

extern "C" SKL_ABIX_DLL_EXPORT const void *abix_cross_instance(void) { return &g_counter; }

extern "C" SKL_ABIX_DLL_EXPORT abix_cross_probe_record abix_cross_probe(void) {
    abix_cross_probe_record probe{};
    probe.runtime_abi_version = ::abix_runtime_abi_version();

    if (const abix_rcu_layout *layout = ::abix_runtime_rcu_layout(); layout != nullptr) {
        probe.rcu_layout_version = layout->version;
        probe.rcu_max_readers = layout->max_readers;
        probe.rcu_cache_line_size = layout->cache_line_size;
        probe.rcu_thread_state_size = layout->thread_state_size;
        probe.rcu_epoch_size = layout->epoch_size;
        probe.rcu_epoch_align = layout->epoch_align;
    }

    // The provider's inline Domain code runs against whichever process-wide
    // libabix-runtime the host loaded. This is the current cross-image C++
    // boundary, exercised through the public LockGuard.
    {
        skl::abix::rcu::LockGuard guard(skl::abix::rcu::Domain::instance());
        probe.domain_enter_ok = guard.valid() ? 1U : 0U;
    }
    {
        auto &domain = skl::abix::rcu::Domain::instance();
        probe.domain_reenter_ok = domain.enter() ? 1U : 0U;
        if (probe.domain_reenter_ok != 0U) domain.exit();
    }

    // The portable C table: the provider must be able to enter the same domain
    // without seeing the Domain class definition of the library that loaded it.
    if (const abix_domain_api *api = ::abix_runtime_domain_api(); api != nullptr) {
        abix_domain *handle = ::abix_runtime_domain_handle(::abix_runtime_process());
        if (handle != nullptr
            && api->abi_version == ABIX_DOMAIN_API_VERSION
            && api->struct_size >= sizeof(abix_domain_api)
            && api->enter != nullptr
            && api->exit != nullptr
            && api->enter(handle) != 0) {
            api->exit(handle);
            probe.domain_api_ok = 1U;
        }
    }

    probe.layout = observed_layout();
    probe.manifest_version = g_manifest.manifest_version;

    probe.allocator_size = 64;
    probe.allocator_ptr = ::abix_allocator_alloc(static_cast<size_t>(probe.allocator_size), 16);
    if (probe.allocator_ptr != nullptr) {
        memset(probe.allocator_ptr, 0xA5, static_cast<size_t>(probe.allocator_size));
    }
    return probe;
}
