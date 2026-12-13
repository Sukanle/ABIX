module;
#include "SKL/ABIX/Macros.h"
#include "SKL/ABIX/CABI/Search.h"

module skl.abix.runtime.capi.types;

import skl.abix.utils;
import skl.abix.conf;
import std.compat;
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

// abix-runtime-search: the compiled hash-index build and lookup algorithms.
//
// Keeping the open-addressing loop out of `Runtime/Search.h` is the point of
// this library: the C++ header only carries the shared layout and inline
// wrappers, so a consumer built with another compiler can still call the same
// versioned C ABI.




namespace {

using namespace skl::abix::runtime;

constexpr uint32_t kHashSlotEmpty = ~uint32_t{0};

void release_index(HashIndex &index) noexcept {
    if (index.slots != nullptr) {
        if (in_slot_pool_window(index.capacity))
            SlotPool::instance().offer(index.slots, index.capacity);
        else
            ::skl::abix::mem::dealloc(index.slots);
        index.slots = nullptr;
    }
    index.capacity = 0;
    index.mask = 0;
}

LookupResult find_linear_impl(
    const Table &t, const char *name, NameHash nh, Sig sig, version_t ver, Index &out) noexcept {
    if (!name || t.magic != skl::abix::TABLE_MAGIC) {
        out = kHashSlotEmpty;
        return LookupResult::BAD_TABLE;
    }
    for (Index i = 0; i < t.count; ++i) {
        const Entry &e = t.entries[i];
        if (e.name_hash != nh) continue;
        if (strcmp(e.name, name) != 0) continue;
        if (ver != 0 && e.version != 0 && e.version != ver) continue;
        if (e.sig != sig) {
            out = i;
            return LookupResult::SIG_MISMATCH;
        }
        out = i;
        return LookupResult::OK;
    }
    out = kHashSlotEmpty;
    return LookupResult::NOT_FOUND;
}

LookupResult find_hash_impl(
    const Table &t, const HashIndex &idx, const char *name, NameHash nh, Sig sig, version_t ver, Index &out) noexcept {
    if (!name || t.magic != skl::abix::TABLE_MAGIC || !idx.valid()) {
        out = kHashSlotEmpty;
        return LookupResult::BAD_TABLE;
    }
    uint32_t pos = nh & idx.mask;
    while (idx.slots[pos].index_plus1 != 0) {
        if (idx.slots[pos].hash == nh) {
            Index i = idx.slots[pos].index_plus1 - 1;
            const Entry &e = t.entries[i];
            if (strcmp(e.name, name) != 0) {
                pos = (pos + 1) & idx.mask;
                continue;
            }
            if (ver != 0 && e.version != 0 && e.version != ver) {
                out = i;
                return LookupResult::VERSION_MISMATCH;
            }
            if (e.sig != sig) {
                out = i;
                return LookupResult::SIG_MISMATCH;
            }
            out = i;
            return LookupResult::OK;
        }
        pos = (pos + 1) & idx.mask;
    }
    out = kHashSlotEmpty;
    return LookupResult::NOT_FOUND;
}

const Entry *lookup_linear_impl(const Table &t, const char *name, NameHash nh, Sig sig) noexcept {
    if (!name || t.magic != skl::abix::TABLE_MAGIC) return nullptr;
    for (Index i = 0; i < t.count; ++i) {
        const Entry &e = t.entries[i];
        if (e.name_hash != nh) continue;
        if (e.sig != sig) continue;
        if (strcmp(e.name, name) == 0) return &e;
    }
    return nullptr;
}

const Entry *lookup_hash_impl(const Table &t, const HashIndex &idx, const char *name, NameHash nh, Sig sig) noexcept {
    if (!name || t.magic != skl::abix::TABLE_MAGIC || !idx.valid()) return nullptr;
    uint32_t pos = nh & idx.mask;
    while (idx.slots[pos].index_plus1 != 0) {
        if (idx.slots[pos].hash == nh) {
            const Entry &e = t.entries[idx.slots[pos].index_plus1 - 1];
            if (e.sig == sig && strcmp(e.name, name) == 0) return &e;
        }
        pos = (pos + 1) & idx.mask;
    }
    return nullptr;
}

const Table &table_ref(const abix_table *table) noexcept { return *reinterpret_cast<const Table *>(table); }
const HashIndex *index_ref(const abix_hash_index *index) noexcept {
    return index != nullptr ? reinterpret_cast<const HashIndex *>(index) : nullptr;
}

}   // namespace

extern "C" {

ABIX_RUNTIME_API uint32_t abix_search_abi_version(void) { return ABIX_SEARCH_API_VERSION; }

ABIX_RUNTIME_API void abix_hash_index_build(
    abix_runtime *runtime, abix_hash_index *c_index, const abix_table *c_table) {
    (void)runtime;
    if (c_index == nullptr || c_table == nullptr) return;
    HashIndex &index = *reinterpret_cast<HashIndex *>(c_index);
    const Table &t = table_ref(c_table);

    release_index(index);
    const uint32_t capacity = next_pow2(t.count * 2);
    if (capacity == 0) return;

    index.capacity = capacity;
    index.mask = capacity - 1;
    if (in_slot_pool_window(capacity)) index.slots = SlotPool::instance().take(capacity);
    if (index.slots == nullptr) {
        index.slots =
            static_cast<HashSlot *>(::skl::abix::mem::alloc_array(capacity, sizeof(HashSlot), alignof(HashSlot)));
        if (index.slots == nullptr) {
            index.capacity = 0;
            index.mask = 0;
            return;
        }
    }

    // One bulk zero: 0 already means "empty" for the index_plus1 encoding.
    memset(index.slots, 0, sizeof(HashSlot) * capacity);

    for (Index i = 0; i < t.count; ++i) {
        const Entry &e = t.entries[i];
        uint32_t pos = e.name_hash & index.mask;
        while (index.slots[pos].index_plus1 != 0)
            pos = (pos + 1) & index.mask;
        index.slots[pos].hash = e.name_hash;
        index.slots[pos].index_plus1 = i + 1;
    }
}

ABIX_RUNTIME_API void abix_hash_index_destroy(abix_runtime *runtime, abix_hash_index *c_index) {
    (void)runtime;
    if (c_index == nullptr) return;
    release_index(*reinterpret_cast<HashIndex *>(c_index));
}

ABIX_RUNTIME_API abix_lookup_result abix_lookup_find_index(abix_runtime *runtime, const abix_table *c_table,
    const abix_hash_index *c_index, const char *name, uint32_t name_hash, uint64_t sig, uint64_t version,
    uint32_t *out) {
    (void)runtime;
    if (out == nullptr) return ABIX_LOOKUP_BAD_TABLE;
    if (c_table == nullptr) {
        *out = kHashSlotEmpty;
        return ABIX_LOOKUP_BAD_TABLE;
    }
    const Table &t = table_ref(c_table);
    const HashIndex *index = index_ref(c_index);
    Index found = kHashSlotEmpty;
    const LookupResult result = index != nullptr && index->valid()
                                  ? find_hash_impl(t, *index, name, name_hash, sig, version, found)
                                  : find_linear_impl(t, name, name_hash, sig, version, found);
    *out = found;
    return static_cast<abix_lookup_result>(result);
}

ABIX_RUNTIME_API const abix_table_entry *abix_lookup_find_entry(abix_runtime *runtime, const abix_table *c_table,
    const abix_hash_index *c_index, const char *name, uint32_t name_hash, uint64_t sig) {
    (void)runtime;
    if (c_table == nullptr) return nullptr;
    const Table &t = table_ref(c_table);
    const HashIndex *index = index_ref(c_index);
    const Entry *entry = index != nullptr && index->valid() ? lookup_hash_impl(t, *index, name, name_hash, sig)
                                                            : lookup_linear_impl(t, name, name_hash, sig);
    return reinterpret_cast<const abix_table_entry *>(entry);
}

}   // extern "C"
