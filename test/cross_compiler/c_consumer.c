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

/*
 * Pure C consumer of the ABIX C ABI.
 *
 * This file is compiled as C, not C++. It covers the runtime/owner/lease
 * headers plus Interface/ModuleABI.h, the C spelling of the module manifest.
 * When a provider path is passed, it also opens the provider, reads
 * abix_module_query_v1 through the C structs and calls the raw adapter.
 */

#include "SKL/ABIX/Binary/BinaryABI.h"
#include "SKL/ABIX/CAPI.h"
#include "SKL/ABIX/Runtime/SearchABI.h"

#include "cross_probe.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef _WIN32
#  include <windows.h>
#else
#  include <dlfcn.h>
#endif

#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(abix_owner_handle) == 32, "abix_owner_handle must stay 32 bytes on 64-bit targets");
_Static_assert(offsetof(abix_owner_handle, destroy) == 16, "abix_owner_handle::destroy offset changed");
_Static_assert(offsetof(abix_owner_handle, module_instance) == 24, "abix_owner_handle::module_instance offset changed");
_Static_assert(sizeof(abix_owner_lease) == 40, "abix_owner_lease must stay 40 bytes on 64-bit targets");
#endif

_Static_assert(ABIX_RUNTIME_ABI_VERSION == SKL_ABIX_VERSION_NUMBER(0, 3, 0), "runtime ABI v0.3.0");
_Static_assert(ABIX_DOMAIN_API_VERSION == SKL_ABIX_VERSION_NUMBER(0, 2, 0), "domain API v0.2.0");
_Static_assert(ABIX_OWNER_LEASE_ABI_VERSION == SKL_ABIX_VERSION_NUMBER(0, 2, 0), "owner/lease ABI v0.2.0");
_Static_assert(ABIX_MANIFEST_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "manifest ABI v0.1.0");
_Static_assert(ABIX_SEARCH_API_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "search API v0.1.0");
_Static_assert(ABIX_BINARY_ABI_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "binary API v0.1.0");
_Static_assert(ABIX_SUCCESS == 0, "abix_status success value");

static int g_fail;

static void check(int ok, const char *what) {
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_fail;
}

#ifdef _WIN32
typedef HMODULE abix_library;
static abix_library open_library(const char *path) { return LoadLibraryA(path); }
static void *load_symbol(abix_library handle, const char *name) { return (void *)GetProcAddress(handle, name); }
static void close_library(abix_library handle) { FreeLibrary(handle); }
#else
typedef void *abix_library;
static abix_library open_library(const char *path) { return dlopen(path, RTLD_NOW | RTLD_LOCAL); }
static void *load_symbol(abix_library handle, const char *name) { return dlsym(handle, name); }
static void close_library(abix_library handle) { dlclose(handle); }
#endif

static abix_module_query_fn query_symbol(abix_library handle) {
    union {
        void *object;
        abix_module_query_fn fn;
    } value;
    value.object = load_symbol(handle, ABIX_MODULE_QUERY_SYMBOL);
    return value.fn;
}

static abix_cross_instance_fn instance_symbol(abix_library handle) {
    union {
        void *object;
        abix_cross_instance_fn fn;
    } value;
    value.object = load_symbol(handle, ABIX_CROSS_INSTANCE_SYMBOL);
    return value.fn;
}

static abix_cross_add_fn add_symbol(uintptr_t entry) {
    union {
        uintptr_t object;
        abix_cross_add_fn fn;
    } value;
    value.object = entry;
    return value.fn;
}

static void check_manifest(const char *path) {
    abix_library handle = open_library(path);
    check(handle != NULL, "C manifest open");
    if (handle == NULL) return;

    abix_module_query_fn query = query_symbol(handle);
    abix_cross_instance_fn instance = instance_symbol(handle);
    check(query != NULL, "C manifest abix_module_query_v1");
    check(instance != NULL, "C manifest abix_cross_instance");
    if (query != NULL && instance != NULL) {
        const abix_module_manifest *manifest = query();
        check(manifest != NULL, "C manifest pointer");
        if (manifest != NULL) {
            check(manifest->manifest_version == ABIX_MANIFEST_VERSION, "C manifest version");
            check(manifest->interface_count == 1, "C manifest interface count");
            if (manifest->interface_count == 1 && manifest->interfaces != NULL) {
                const abix_interface_manifest_entry *entry = &manifest->interfaces[0];
                check(entry->interface_id.lo == ABIX_CROSS_IFACE_LO && entry->interface_id.hi == ABIX_CROSS_IFACE_HI,
                    "C manifest interface id");
                check(entry->interface_version == ABIX_CROSS_IFACE_VERSION, "C manifest interface version");
                check(entry->method_count == 1 && entry->methods != NULL, "C manifest methods");
                if (entry->method_count == 1 && entry->methods != NULL) {
                    const abix_interface_method *method = &entry->methods[0];
                    check(method->signature.lo == ABIX_CROSS_METHOD_SIG_LO
                              && method->signature.hi == ABIX_CROSS_METHOD_SIG_HI,
                        "C manifest method signature");
                    check(method->entry != 0, "C manifest method entry");
                    if (method->entry != 0) {
                        abix_cross_add_fn add = add_symbol(method->entry);
                        check(add(instance(), ABIX_CROSS_ADD_ARG) == ABIX_CROSS_ADD_BASE + ABIX_CROSS_ADD_ARG,
                            "C manifest adapter call");
                    }
                }
            }
        }
    }
    close_library(handle);
}

int main(int argc, char **argv) {
    abix_runtime *runtime = abix_runtime_process();
    check(runtime != NULL, "abix_runtime_process");
    check(abix_runtime_abi_version() == ABIX_RUNTIME_ABI_VERSION, "abix_runtime_abi_version");
    check(abix_search_abi_version() == ABIX_SEARCH_API_VERSION, "abix_search_abi_version");
    check(abix_binary_abi_version() == ABIX_BINARY_ABI_VERSION, "abix_binary_abi_version");

    const abix_rcu_layout *layout = abix_runtime_rcu_layout();
    check(layout != NULL, "abix_runtime_rcu_layout");
    if (layout != NULL) {
        check(layout->version == ABIX_RUNTIME_RCU_LAYOUT_VERSION, "RCU layout version");
        check(layout->max_readers > 0, "RCU max_readers");
        check(layout->thread_state_size > 0, "RCU thread_state_size");
    }

    const abix_domain_api *domain_api = abix_runtime_domain_api();
    abix_domain *domain = abix_runtime_domain_handle(runtime);
    check(domain_api != NULL && domain != NULL, "abix_domain_api");
    if (domain_api != NULL && domain != NULL) {
        check(domain_api->abi_version == ABIX_DOMAIN_API_VERSION, "domain API version");
        check(domain_api->struct_size >= sizeof(abix_domain_api), "domain API struct size");
        check(domain_api->enter(domain) != 0, "domain API enter");
        domain_api->exit(domain);
    }

    /* The allocator table is a C ABI even though it is implemented in C++. */
    void *p = abix_allocator_alloc(64, 16);
    check(p != NULL, "abix_allocator_alloc");
    if (p != NULL) abix_allocator_free(p);

    /* Static layout facts the C compiler just proved. */
    check(sizeof(abix_owner_handle) == 32, "sizeof(abix_owner_handle)");
    check(offsetof(abix_owner_handle, mode) == sizeof(void *), "abix_owner_handle::mode offset");
    check(offsetof(abix_owner_handle, flags) == sizeof(void *) + 4, "abix_owner_handle::flags offset");

    if (argc > 1) check_manifest(argv[1]);

    printf("C_CONSUMER_RESULT fail=%d\n", g_fail);
    return g_fail == 0 ? 0 : 1;
}
