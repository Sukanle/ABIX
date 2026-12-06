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

// Host half of the cross-compiler acceptance fixture.
//
// The host is compiled and linked by one toolchain but may be run against the
// runtime and the provider produced by another. It checks only the C ABI:
//
//   * abix_runtime_* values and the RCU layout record;
//   * the provider's struct sizes and field offsets;
//   * the module manifest and its raw adapter entry;
//   * allocator ownership: provider allocates, host frees;
//   * the provider's own inline Domain enter/exit against the loaded runtime.

#include "SKL/ABIX/Error/Diagnostics.h"
#include "SKL/ABIX/Interface/Module.h"
#include "SKL/ABIX/Interface/OwnerLease.h"
#include "SKL/ABIX/RCU/Domain.h"
#include "SKL/ABIX/CABI/Runtime.h"
#include "SKL/ABIX/CABI/Allocator.h"

#include "cross_probe.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#  include <windows.h>
#else
#  include <dlfcn.h>
#endif

namespace {

using skl::abix::poly::InterfaceManifestEntry;
using skl::abix::poly::InterfaceMethod;
using skl::abix::poly::ModuleManifest;

int g_pass = 0;
int g_fail = 0;

void check(bool ok, const char *what) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (ok)
        ++g_pass;
    else
        ++g_fail;
}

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

void check_layout(const abix_cross_layout &provider, const abix_cross_layout &host) {
    check(provider.probe_size == host.probe_size, "layout probe struct");
    check(provider.owner_handle_size == host.owner_handle_size, "layout abix_owner_handle size");
    check(
        provider.owner_handle_destroy_offset == host.owner_handle_destroy_offset, "layout abix_owner_handle::destroy");
    check(provider.owner_handle_module_instance_offset == host.owner_handle_module_instance_offset,
        "layout abix_owner_handle::module_instance");
    check(provider.module_manifest_size == host.module_manifest_size, "layout ModuleManifest");
    check(
        provider.interface_manifest_entry_size == host.interface_manifest_entry_size, "layout InterfaceManifestEntry");
    check(provider.interface_method_size == host.interface_method_size, "layout InterfaceMethod");
    check(provider.rcu_layout_size == host.rcu_layout_size, "layout abix_rcu_layout");
    check(provider.domain_size == host.domain_size, "layout rcu::Domain size");
    check(provider.domain_align == host.domain_align, "layout rcu::Domain alignment");
    check(provider.lockguard_size == host.lockguard_size, "layout rcu::LockGuard");
    check(provider.domain_api_size == host.domain_api_size, "layout abix_domain_api");
}

using ModuleQueryFn = const ModuleManifest *(*)();
using InstanceFn = const void *(*)();
using ProbeFn = abix_cross_probe_record (*)();
using AddFn = int32_t (*)(const void *, int32_t);

}   // namespace

int main(int argc, char **argv) {
    if (argc < 2) {
        printf("CROSS_FAIL missing provider path\n");
        return 2;
    }
    const char *path = argv[1];

#ifdef _WIN32
    HMODULE handle = LoadLibraryA(path);
    if (handle == nullptr) {
        printf("CROSS_FAIL LoadLibraryA(%s)\n", path);
        return 2;
    }
#  define ABIX_CROSS_SYMBOL(name) reinterpret_cast<void *>(GetProcAddress(handle, name))
#else
    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (handle == nullptr) {
        printf("CROSS_FAIL dlopen(%s): %s\n", path, dlerror());
        return 2;
    }
#  define ABIX_CROSS_SYMBOL(name) dlsym(handle, name)
#endif

    auto *query = reinterpret_cast<ModuleQueryFn>(ABIX_CROSS_SYMBOL(ABIX_MODULE_QUERY_SYMBOL));
    auto *instance = reinterpret_cast<InstanceFn>(ABIX_CROSS_SYMBOL(ABIX_CROSS_INSTANCE_SYMBOL));
    auto *probe_fn = reinterpret_cast<ProbeFn>(ABIX_CROSS_SYMBOL(ABIX_CROSS_PROBE_SYMBOL));

#ifndef _WIN32
    // The matrix deliberately selects the runtime library through the loader
    // path. Report the file that actually won, so a test run cannot silently
    // fall back to the host's own build.
    if (void *symbol = dlsym(RTLD_DEFAULT, "abix_runtime_abi_version"); symbol != nullptr) {
        Dl_info info{};
        if (dladdr(symbol, &info) != 0 && info.dli_fname != nullptr) printf("RUNTIME_LIB %s\n", info.dli_fname);
    }
#endif

    check(query != nullptr, "symbol abix_module_query");
    check(instance != nullptr, "symbol abix_cross_instance");
    check(probe_fn != nullptr, "symbol abix_cross_probe");
    if (query == nullptr || instance == nullptr || probe_fn == nullptr) {
        printf("CROSS_RESULT pass=%d fail=%d\n", g_pass, g_fail);
        return 1;
    }

    const abix_cross_probe_record probe = probe_fn();
    check(probe.runtime_abi_version == ::abix_runtime_abi_version(), "runtime ABI version");
    check(probe.runtime_abi_version == ABIX_RUNTIME_ABI_VERSION, "runtime ABI version is the header's");
    check(probe.manifest_version == skl::abix::poly::abix_manifest_version, "manifest version");

    const abix_rcu_layout *layout = ::abix_runtime_rcu_layout();
    check(layout != nullptr, "abix_runtime_rcu_layout");
    if (layout != nullptr) {
        check(probe.rcu_layout_version == layout->version, "RCU layout version");
        check(probe.rcu_max_readers == layout->max_readers, "RCU max_readers");
        check(probe.rcu_cache_line_size == layout->cache_line_size, "RCU cache_line_size");
        check(probe.rcu_thread_state_size == layout->thread_state_size, "RCU thread_state_size");
        check(probe.rcu_epoch_size == layout->epoch_size, "RCU epoch_size");
        check(probe.rcu_epoch_align == layout->epoch_align, "RCU epoch_align");
    }

    check_layout(probe.layout, observed_layout());

    check(probe.domain_enter_ok == 1U, "provider Domain enter");
    check(probe.domain_reenter_ok == 1U, "provider Domain re-enter");
    check(probe.domain_api_ok == 1U, "provider abix_domain_api");

    const abix_domain_api *domain_api = ::abix_runtime_domain_api();
    abix_domain *domain_handle = ::abix_runtime_domain_handle(::abix_runtime_process());
    check(domain_api != nullptr && domain_handle != nullptr, "host abix_domain_api table");
    if (domain_api != nullptr && domain_handle != nullptr) {
        check(domain_api->abi_version == ABIX_DOMAIN_API_VERSION, "domain API version");
        check(domain_api->struct_size >= sizeof(abix_domain_api), "domain API struct size");
        check(domain_api->enter(domain_handle) != 0, "host domain API enter");
        domain_api->exit(domain_handle);
    }

    check(probe.allocator_ptr != nullptr, "provider allocation");
    if (probe.allocator_ptr != nullptr) {
        check(probe.allocator_size >= 64, "provider allocation size");
        bool pattern = true;
        const auto *bytes = static_cast<const unsigned char *>(probe.allocator_ptr);
        for (size_t i = 0; i < 64; ++i)
            pattern = pattern && bytes[i] == 0xA5;
        check(pattern, "provider allocation contents");
        // The host releases memory produced by the provider. Both go through
        // the process-wide allocator table, so this must not depend on the CRT.
        ::abix_allocator_free(probe.allocator_ptr);
    }

    const ModuleManifest *manifest = query();
    check(manifest != nullptr, "manifest pointer");
    if (manifest != nullptr) {
        check(skl::abix::poly::validate_manifest(manifest) == skl::abix::poly::ManifestStatus::ok, "manifest valid");

        const InterfaceManifestEntry *found = nullptr;
        for (uint32_t i = 0; i < manifest->interface_count; ++i) {
            const InterfaceManifestEntry &entry = manifest->interfaces[i];
            if (entry.interface_id == skl::abix::poly::InterfaceId{ABIX_CROSS_IFACE_LO, ABIX_CROSS_IFACE_HI}) {
                found = &entry;
                break;
            }
        }
        check(found != nullptr, "manifest interface id");
        if (found != nullptr) {
            check(found->interface_version == ABIX_CROSS_IFACE_VERSION, "manifest interface version");
            check(found->method_count == 1, "manifest method count");
            if (found->method_count == 1) {
                const InterfaceMethod &method = found->methods[0];
                check(method.slot == 0, "manifest method slot");
                check(
                    method.signature.lo == ABIX_CROSS_METHOD_SIG_LO && method.signature.hi == ABIX_CROSS_METHOD_SIG_HI,
                    "manifest method signature");
                check(method.entry != 0, "manifest method entry");

                // The actual cross-compiler call: a raw adapter pointer with the
                // signature the manifest advertises.
                auto add = reinterpret_cast<AddFn>(method.entry);
                const int32_t result = add(instance(), ABIX_CROSS_ADD_ARG);
                check(result == ABIX_CROSS_ADD_BASE + ABIX_CROSS_ADD_ARG, "adapter call result");
            }
        }
    }

    printf("CROSS_RESULT pass=%d fail=%d\n", g_pass, g_fail);

#ifdef _WIN32
    FreeLibrary(handle);
#else
    dlclose(handle);
#endif
#undef ABIX_CROSS_SYMBOL
    return g_fail == 0 ? 0 : 1;
}
