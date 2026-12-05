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
#ifndef SKL_ABIX_RUNTIME_SEARCH_ABI_H
#define SKL_ABIX_RUNTIME_SEARCH_ABI_H

// C ABI for the ABIX table hash index.
//
// `Runtime/Search.h` keeps the C++ spelling and the process-pool/allocator
// integration, but the open-addressing build and lookup algorithms live in
// `abix-runtime-search`. The records below are the wire layout shared with that
// library; the C++ `Entry`, `Table`, `HashSlot` and `HashIndex` are asserted to
// have the same size and offsets in `Search.h`.
//
// The index is a bind-time structure: `dll::Function::call` never crosses this
// ABI. The C surface is versioned so a consumer built against a different
// `Search.h` fails closed instead of reinterpreting the slots.

#include <stddef.h>
#include <stdint.h>

#include "SKL/ABIX/Runtime/RuntimeABI.h"
#include "SKL/ABIX/Util/Version.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ABIX_SEARCH_API_VERSION_MAJOR 0
#define ABIX_SEARCH_API_VERSION_MINOR 1
#define ABIX_SEARCH_API_VERSION_PATCH 0

#define ABIX_SEARCH_API_VERSION \
    SKL_ABIX_VERSION_NUMBER(ABIX_SEARCH_API_VERSION_MAJOR, ABIX_SEARCH_API_VERSION_MINOR, ABIX_SEARCH_API_VERSION_PATCH)

#define ABIX_SEARCH_API_VERSION_STRING \
    SKL_ABIX_VERSION_STRING_TRIPLE(    \
        ABIX_SEARCH_API_VERSION_MAJOR, ABIX_SEARCH_API_VERSION_MINOR, ABIX_SEARCH_API_VERSION_PATCH)

// C spelling of `runtime::Entry` and `runtime::Table`. `name` is owned by the
// provider and must stay alive for as long as the table is used.
typedef struct abix_table_entry {
    const char *name;
    uint64_t sig;
    uint64_t version;
    uintptr_t fnptr;
    uint32_t name_hash;
    uint32_t flags;
} abix_table_entry;

typedef struct abix_table {
    uint32_t count;
    uint32_t magic;
    uint32_t format_version;
    uint32_t reserved;
    const abix_table_entry *entries;
} abix_table;

// C spelling of `runtime::HashSlot`. A slot stores `entry_index + 1`; zero is
// the empty marker.
typedef struct abix_hash_slot {
    uint32_t hash;
    uint32_t index_plus1;
} abix_hash_slot;

// C spelling of `runtime::HashIndex`. The consumer owns the record, the library
// owns the slot buffer it allocates in `abix_hash_index_build` until
// `abix_hash_index_destroy` parks or releases it.
typedef struct abix_hash_index {
    abix_hash_slot *slots;
    uint32_t capacity;
    uint32_t mask;
} abix_hash_index;

// Lookup outcome. Values match `contract::LookupResult` and are part of the
// in-process compatibility surface.
typedef enum abix_lookup_result {
    ABIX_LOOKUP_OK = 0,
    ABIX_LOOKUP_NOT_FOUND = 1,
    ABIX_LOOKUP_SIG_MISMATCH = 2,
    ABIX_LOOKUP_VERSION_MISMATCH = 3,
    ABIX_LOOKUP_BAD_TABLE = 4
} abix_lookup_result;

// Version probe. A consumer that does not understand the returned value must
// not call the remaining entries.
ABIX_RUNTIME_API uint32_t abix_search_abi_version(void);

// Builds `index` from `table`. The previous buffer in `index` is released first.
// A zero-sized allocation is reported as a null `slots` pointer with zero
// capacity/mask; the caller keeps the old behaviour of falling back to a linear
// scan.
ABIX_RUNTIME_API void abix_hash_index_build(abix_runtime *runtime, abix_hash_index *index, const abix_table *table);

// Releases (or parks in the process-wide slot pool) the buffer in `index` and
// resets the record.
ABIX_RUNTIME_API void abix_hash_index_destroy(abix_runtime *runtime, abix_hash_index *index);

// Linear or indexed lookup, selected by `index->slots`. `out` receives the
// entry index on hit and on signature/version mismatch; it receives
// `UINT32_MAX` otherwise.
ABIX_RUNTIME_API abix_lookup_result abix_lookup_find_index(abix_runtime *runtime, const abix_table *table,
    const abix_hash_index *index, const char *name, uint32_t name_hash, uint64_t sig, uint64_t version, uint32_t *out);

// Pointer lookup. Returns null when the table is malformed or the entry is not
// found; `index` may be null or empty to force a linear scan.
ABIX_RUNTIME_API const abix_table_entry *abix_lookup_find_entry(abix_runtime *runtime, const abix_table *table,
    const abix_hash_index *index, const char *name, uint32_t name_hash, uint64_t sig);

#ifdef __cplusplus
}
#endif

#if defined(__cplusplus)
static_assert(ABIX_SEARCH_API_VERSION == SKL_ABIX_VERSION_NUMBER(0, 1, 0), "search API v0.1.0");
static_assert(offsetof(abix_table_entry, name) == 0, "abix_table_entry layout changed");
#  if UINTPTR_MAX == UINT64_MAX
static_assert(sizeof(abix_table_entry) == 40, "abix_table_entry layout changed");
static_assert(offsetof(abix_table_entry, name_hash) == 32, "abix_table_entry layout changed");
static_assert(sizeof(abix_table) == 24, "abix_table layout changed");
static_assert(sizeof(abix_hash_slot) == 8, "abix_hash_slot layout changed");
static_assert(sizeof(abix_hash_index) == 16, "abix_hash_index layout changed");
#  endif
static_assert(ABIX_LOOKUP_OK == 0 && ABIX_LOOKUP_BAD_TABLE == 4, "lookup result values changed");
#endif

#endif   // SKL_ABIX_RUNTIME_SEARCH_ABI_H
