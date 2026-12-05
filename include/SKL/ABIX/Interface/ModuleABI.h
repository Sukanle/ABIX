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
#ifndef SKL_ABIX_INTERFACE_MODULE_ABI_H
#define SKL_ABIX_INTERFACE_MODULE_ABI_H

/*
 * C-visible spelling of the module manifest.
 *
 * `Interface/Module.h` is the C++ header: it carries the validation helpers and
 * the C++ type names. This header owns the same layout in plain C so a C
 * consumer (or a generator for Rust/Zig) can read `abix_module_query_v1`
 * without a C++ compiler. `Module.h` and `Contract.h` assert that every C++
 * field has the same size and offset as the C spelling; if one side changes,
 * the C++ build fails instead of the two definitions drifting apart.
 */

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/Util/Config.h"
#include "SKL/ABIX/Util/Version.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Version of the manifest ABI itself, not of the provider's interfaces. */
#define ABIX_MANIFEST_VERSION_MAJOR 0
#define ABIX_MANIFEST_VERSION_MINOR 1
#define ABIX_MANIFEST_VERSION_PATCH 0

#define ABIX_MANIFEST_VERSION \
    SKL_ABIX_VERSION_NUMBER(ABIX_MANIFEST_VERSION_MAJOR, ABIX_MANIFEST_VERSION_MINOR, ABIX_MANIFEST_VERSION_PATCH)

#define ABIX_MANIFEST_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(  \
        ABIX_MANIFEST_VERSION_MAJOR, ABIX_MANIFEST_VERSION_MINOR, ABIX_MANIFEST_VERSION_PATCH)

/* The fixed export a provider exposes; the platform export table is only
 * consulted for this symbol. */
#define ABIX_MODULE_QUERY_SYMBOL "abix_module_query_v1"

/* Sanity bounds so a malformed manifest cannot drive an unbounded loop. */
// clang-format off
// Plain literals keep this header valid C11; see the note in Version.h.
#define ABIX_MAX_MANIFEST_INTERFACES 4096u
#define ABIX_MAX_MANIFEST_METHODS 65536u
// clang-format on

/* The two 64-bit halves of a Hash128. The C spelling is a plain struct; the
 * C++ `Hash128` / `InterfaceId` / `InterfaceMethodHash` are aliases of the same
 * 16-byte value. */
typedef struct abix_hash128 {
    uint64_t lo;
    uint64_t hi;
} abix_hash128;

/* One interface method's adapter. `signature` is the method ABI signature hash
 * recorded by AMC; `entry` is the adapter entry point, called with the object
 * handle as its first argument. A zero `entry` means the slot is unbound. */
typedef struct abix_interface_method {
    abix_hash128 signature;
    uintptr_t entry;
    uint32_t slot;
    uint32_t flags;
} abix_interface_method;

/* One interface implementation advertised by a module. `methods` points at a
 * provider-owned adapter table. */
typedef struct abix_interface_manifest_entry {
    abix_hash128 interface_id;
    uint32_t interface_version;
    uint32_t flags;
    const abix_interface_method *methods;
    uint32_t method_count;
    uint32_t reserved;
} abix_interface_manifest_entry;

/* The module manifest returned by `abix_module_query_v1`. `extensions` is an
 * opaque, optional, forward-compatible region. */
typedef struct abix_module_manifest {
    uint32_t manifest_version;
    uint32_t module_abi_version;
    uint32_t flags;
    uint32_t interface_count;
    const abix_interface_manifest_entry *interfaces;
    uint32_t extension_count;
    uint32_t reserved;
    const void *extensions;
} abix_module_manifest;

typedef const abix_module_manifest *(*abix_module_query_fn)(void);

#ifdef __cplusplus
}
#endif

#if defined(__cplusplus)
static_assert(sizeof(abix_hash128) == 16, "abix_hash128 wire layout changed");
static_assert(sizeof(abix_interface_method) == 32, "abix_interface_method wire layout changed");
static_assert(sizeof(abix_interface_manifest_entry) == 40, "abix_interface_manifest_entry wire layout changed");
static_assert(sizeof(abix_module_manifest) == 40, "abix_module_manifest wire layout changed");
#  if UINTPTR_MAX == UINT64_MAX
static_assert(offsetof(abix_interface_method, entry) == 16, "abix_interface_method::entry offset changed");
static_assert(
    offsetof(abix_interface_manifest_entry, methods) == 24, "abix_interface_manifest_entry::methods offset changed");
static_assert(offsetof(abix_module_manifest, interfaces) == 16, "abix_module_manifest::interfaces offset changed");
static_assert(offsetof(abix_module_manifest, extensions) == 32, "abix_module_manifest::extensions offset changed");
#  endif
#else
_Static_assert(sizeof(abix_hash128) == 16, "abix_hash128 wire layout changed");
_Static_assert(sizeof(abix_interface_method) == 32, "abix_interface_method wire layout changed");
_Static_assert(sizeof(abix_interface_manifest_entry) == 40, "abix_interface_manifest_entry wire layout changed");
_Static_assert(sizeof(abix_module_manifest) == 40, "abix_module_manifest wire layout changed");
#  if UINTPTR_MAX == UINT64_MAX
_Static_assert(offsetof(abix_interface_method, entry) == 16, "abix_interface_method::entry offset changed");
_Static_assert(
    offsetof(abix_interface_manifest_entry, methods) == 24, "abix_interface_manifest_entry::methods offset changed");
_Static_assert(offsetof(abix_module_manifest, interfaces) == 16, "abix_module_manifest::interfaces offset changed");
_Static_assert(offsetof(abix_module_manifest, extensions) == 32, "abix_module_manifest::extensions offset changed");
#  endif
#endif

#if defined(__cplusplus)
#  define ABIX_MODULE_QUERY_LINKAGE extern "C"
#else
#  define ABIX_MODULE_QUERY_LINKAGE
#endif

/* Define the fixed provider entry in C. A C++ provider uses
 * `SKL_ABIX_DEFINE_MODULE_QUERY` from Interface/Module.h instead. */
#define ABIX_DEFINE_MODULE_QUERY(manifest_expression)                                                      \
    ABIX_MODULE_QUERY_LINKAGE SKL_ABIX_DLL_EXPORT const abix_module_manifest *abix_module_query_v1(void) { \
        return (manifest_expression);                                                                      \
    }

#endif /* SKL_ABIX_INTERFACE_MODULE_ABI_H */
