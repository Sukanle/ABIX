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
#ifndef SKL_ABIX_INTERFACE_OWNER_LEASE_ABI_H
#define SKL_ABIX_INTERFACE_OWNER_LEASE_ABI_H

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

#ifdef __cplusplus
#  include "SKL/ABIX/Error/ErrorCode.h"

namespace skl::abix {

[[nodiscard]] constexpr ErrorCode to_error_code(abix_status status) noexcept {
    switch (status) {
        case ABIX_SUCCESS:            return success();
        case ABIX_ERROR_INVALID:      return ErrorCode{call_domain, 7, 0};     // CallError::invalid
        case ABIX_ERROR_NOT_FOUND:    return ErrorCode{module_domain, 7, 0};   // ModuleStatus::not_registered
        case ABIX_ERROR_STALE_HANDLE: return ErrorCode{call_domain, 5, 0};     // CallError::stale_handle
        case ABIX_ERROR_BUSY:         return ErrorCode{module_domain, 8, 0};   // ModuleStatus::busy
        case ABIX_ERROR_UNLOADING:    return ErrorCode{call_domain, 9, 0};     // CallError::unloading
    }
    return ErrorCode{call_domain, static_cast<int32_t>(status), 0};
}

[[nodiscard]] constexpr bool is_success(abix_status status) noexcept { return status == ABIX_SUCCESS; }

static_assert(ABIX_OWNER_LEASE_ABI_VERSION == SKL_ABIX_VERSION_NUMBER(0, 2, 0), "owner/lease ABI v0.2.0 layout");
static_assert(ABIX_OWNER_ABI_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "owner handle ABI v0.1.0 layout");
static_assert(ABIX_LEASE_API_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "lease API v0.1.0 layout");
static_assert(ABIX_SUCCESS == 0, "abix_status values are a stable C ABI");
static_assert(ABIX_ERROR_UNLOADING == 5, "abix_status values are a stable C ABI");
static_assert(is_success(to_error_code(ABIX_SUCCESS)), "ABIX_SUCCESS maps to canonical success");
static_assert(!is_success(to_error_code(ABIX_ERROR_BUSY)), "ABIX_ERROR_BUSY maps to failure");

static_assert(offsetof(abix_owner_handle, object) == 0, "abix_owner_handle layout changed");
static_assert(offsetof(abix_owner_handle, mode) == sizeof(void *), "abix_owner_handle layout changed");
static_assert(offsetof(abix_owner_handle, flags) == sizeof(void *) + 4, "abix_owner_handle layout changed");
static_assert(alignof(abix_owner_handle) >= alignof(void *), "abix_owner_handle alignment changed");
static_assert(sizeof(abix_owner_handle) >= sizeof(void *) + 8 + sizeof(void *), "abix_owner_handle size changed");
static_assert(offsetof(abix_owner_lease, owner) == 0, "abix_owner_lease layout changed");
static_assert(offsetof(abix_owner_lease, lease) == sizeof(abix_owner_handle), "abix_owner_lease layout changed");

#  if UINTPTR_MAX == UINT64_MAX
static_assert(offsetof(abix_owner_handle, destroy) == 16, "abix_owner_handle layout changed");
static_assert(offsetof(abix_owner_handle, module_instance) == 24, "abix_owner_handle layout changed");
static_assert(sizeof(abix_owner_handle) == 32, "abix_owner_handle layout changed");
static_assert(alignof(abix_owner_handle) == 8, "abix_owner_handle alignment changed");
static_assert(sizeof(abix_owner_lease) == 40, "abix_owner_lease layout changed");
static_assert(alignof(abix_owner_lease) == 8, "abix_owner_lease alignment changed");
#  endif

}   // namespace skl::abix

#else
_Static_assert(offsetof(abix_owner_handle, object) == 0, "abix_owner_handle layout changed");
_Static_assert(offsetof(abix_owner_handle, mode) == sizeof(void *), "abix_owner_handle layout changed");
_Static_assert(offsetof(abix_owner_handle, flags) == sizeof(void *) + 4, "abix_owner_handle layout changed");
_Static_assert(offsetof(abix_owner_lease, owner) == 0, "abix_owner_lease layout changed");
#endif

#endif   // SKL_ABIX_INTERFACE_OWNER_LEASE_ABI_H
