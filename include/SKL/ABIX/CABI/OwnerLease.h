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
#ifndef SKL_ABIX_CABI_OWNER_LEASE_H
#define SKL_ABIX_CABI_OWNER_LEASE_H

// Canonical owner + lease C ABI.
//
// An owner handle is a transfer record, not a lifetime. An owned/copied handle
// may only be released while the consumer holds a live `abix_lease` for
// `module_instance`; the lease keeps the module that owns `destroy` mapped. A
// safe consumer therefore holds an `abix_owner_lease` (handle + lease token),
// releases the object first, then the lease.
//
// Modes: borrowed = 0 (the borrower must not release), owned = 1 (exclusive
// ownership, released through `destroy`), copied = 2 (independent copy, released
// through its own `destroy`). A shared/weak owner is out of scope.
//
// There is no process-wide ABIX lease registry: the Host owns the registry and
// passes the `abix_lease_api` function table to Rust/Zig consumers.

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/Util/Version.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ABIX_OWNER_LEASE_ABI_VERSION_MAJOR 0
#define ABIX_OWNER_LEASE_ABI_VERSION_MINOR 2
#define ABIX_OWNER_LEASE_ABI_VERSION_PATCH 0
#define ABIX_OWNER_ABI_VERSION_MAJOR 0
#define ABIX_OWNER_ABI_VERSION_MINOR 1
#define ABIX_OWNER_ABI_VERSION_PATCH 0
#define ABIX_LEASE_API_VERSION_MAJOR 0
#define ABIX_LEASE_API_VERSION_MINOR 1
#define ABIX_LEASE_API_VERSION_PATCH 0

#define ABIX_OWNER_LEASE_ABI_VERSION \
    SKL_ABIX_VERSION_NUMBER(         \
        ABIX_OWNER_LEASE_ABI_VERSION_MAJOR, ABIX_OWNER_LEASE_ABI_VERSION_MINOR, ABIX_OWNER_LEASE_ABI_VERSION_PATCH)
#define ABIX_OWNER_ABI_VERSION \
    SKL_ABIX_VERSION_NUMBER(ABIX_OWNER_ABI_VERSION_MAJOR, ABIX_OWNER_ABI_VERSION_MINOR, ABIX_OWNER_ABI_VERSION_PATCH)
#define ABIX_LEASE_API_VERSION \
    SKL_ABIX_VERSION_NUMBER(ABIX_LEASE_API_VERSION_MAJOR, ABIX_LEASE_API_VERSION_MINOR, ABIX_LEASE_API_VERSION_PATCH)

#define ABIX_OWNER_LEASE_ABI_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(         \
        ABIX_OWNER_LEASE_ABI_VERSION_MAJOR, ABIX_OWNER_LEASE_ABI_VERSION_MINOR, ABIX_OWNER_LEASE_ABI_VERSION_PATCH)
#define ABIX_OWNER_ABI_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(   \
        ABIX_OWNER_ABI_VERSION_MAJOR, ABIX_OWNER_ABI_VERSION_MINOR, ABIX_OWNER_ABI_VERSION_PATCH)
#define ABIX_LEASE_API_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(   \
        ABIX_LEASE_API_VERSION_MAJOR, ABIX_LEASE_API_VERSION_MINOR, ABIX_LEASE_API_VERSION_PATCH)

typedef enum abix_owner_mode {
    ABIX_OWNER_BORROWED = 0,
    ABIX_OWNER_OWNED = 1,
    ABIX_OWNER_COPIED = 2
} abix_owner_mode;

typedef void (*abix_owner_destroy_fn)(void *object);

typedef struct abix_owner_handle {
    void *object;                    // opaque object identity, 0 when invalid
    uint32_t mode;                   // abix_owner_mode
    uint32_t flags;                  // must be 0 in v1
    abix_owner_destroy_fn destroy;   // creator's release entry, required for owned/copied
    uint64_t module_instance;        // creator module instance; 0 = unavailable
} abix_owner_handle;

typedef struct abix_lease_registry abix_lease_registry;
typedef uint64_t abix_module_instance;
typedef uint64_t abix_lease;

#define ABIX_LEASE_INVALID UINT64_C(0)

typedef enum abix_status {
    ABIX_SUCCESS = 0,
    ABIX_ERROR_INVALID = 1,
    ABIX_ERROR_NOT_FOUND = 2,
    ABIX_ERROR_STALE_HANDLE = 3,
    ABIX_ERROR_BUSY = 4,
    ABIX_ERROR_UNLOADING = 5
} abix_status;

// Host-owned function table. `registry_create` / `registry_destroy` are Host
// operations; Rust/Zig consumers only use `acquire` / `release`.
typedef struct abix_lease_api {
    uint32_t abi_version;
    uint32_t struct_size;
    void *host_context;

    abix_status (*registry_create)(void *host_context, abix_lease_registry **out_registry);
    abix_status (*registry_destroy)(void *host_context, abix_lease_registry *registry);
    abix_status (*acquire)(
        void *host_context, abix_lease_registry *registry, abix_module_instance module, abix_lease *out_lease);
    void (*release)(void *host_context, abix_lease_registry *registry, abix_lease lease);
} abix_lease_api;

// Safe consumer-side pair: the creator's owner handle plus the lease that keeps
// its module mapped. Release order is owner first, then lease.
typedef struct abix_owner_lease {
    abix_owner_handle owner;
    abix_lease lease;
} abix_owner_lease;

#ifdef __cplusplus
}
#endif

/*
 * This header is the C-only owner/lease ABI. The C++ error mapping and the
 * layout assertions that need static_assert/alignof live in
 * `SKL/ABIX/Interface/OwnerLease.h`, which includes this file.
 */
#ifndef __cplusplus
_Static_assert(offsetof(abix_owner_handle, object) == 0, "abix_owner_handle layout changed");
_Static_assert(offsetof(abix_owner_handle, mode) == sizeof(void *), "abix_owner_handle layout changed");
_Static_assert(offsetof(abix_owner_handle, flags) == sizeof(void *) + 4, "abix_owner_handle layout changed");
_Static_assert(offsetof(abix_owner_lease, owner) == 0, "abix_owner_lease layout changed");
#endif

#endif   // SKL_ABIX_CABI_OWNER_LEASE_H
