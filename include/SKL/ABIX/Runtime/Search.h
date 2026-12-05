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
#ifndef SKL_ABIX_RUNTIME_SEARCH_H
#define SKL_ABIX_RUNTIME_SEARCH_H

#include <stddef.h>
#include <string.h>

#include <new>

#include "SKL/ABIX/Contract/Result.h"
#include "SKL/ABIX/Runtime/RuntimeABI.h"
#include "SKL/ABIX/Runtime/SearchABI.h"
#include "SKL/ABIX/Util/Atomic.h"
#include "SKL/ABIX/Util/Mem.h"
#include "SKL/ABIX/Util/Tsan.h"

#include "SKL/ABIX/Runtime/Type.h"

namespace skl::abix::runtime {

// The lookup result moved to the contract layer so a consumer can inspect a
// table without linking the runtime. The runtime spelling remains an alias;
// existing call sites and their `LookupResult::ok` enumerators keep working.
using LookupResult = ::skl::abix::contract::LookupResult;

// ============================================================
// Hash index — runtime-only, open-addressing with linear probing
// ============================================================
//
// The algorithm lives in `abix-runtime-search`; this header owns the shared
// layout and the inline wrappers. Build and lookup are bind/reload-time work,
// not a per-call path, so crossing the versioned C ABI here does not put an
// indirect call inside `Function::call`.

#define SKL_ABIX_HASHSLOT_EMPTY ~skl::abix::runtime::index_t{0}
#define SKL_ABIX_HASH_THRESHOLD 64

// A slot stores the entry index **plus one**, so 0 is a valid "empty" marker and
// the whole array can be zeroed in bulk instead of running a per-slot init loop.
// (0xFFFFFFFF stays the "no result" value for lookup `out` parameters, which is
// unrelated to how a slot records occupancy.)
struct HashSlot {
    name_hash_t hash;
    index_t index_plus1;
};

inline constexpr uint32_t next_pow2(uint32_t v) noexcept {
    if (v == 0) return 1;
    v--;
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    return v + 1;
}

// ---------------------------------------------------------------- buffer pool

// `build` allocates the slot array and `destroy` releases it, and the reload path
// does both on every swap, so the allocator sits on the reload path exactly where
// the table is large. Keeping one freed buffer removes that allocation from about
// one build in eight - RCU reclaim only runs every SKL_ABIX_RCU_EPOCH_BATCH
// synchronize calls, so buffers are released in batches - which is worth a few
// percent of the index build rather than all of it. The pool is therefore
// deliberately minimal:
//
//   * at most one buffer, and only inside the window below (both bounds in slots).
//     Below the floor the allocator's own reuse already covers the cost; above the
//     ceiling a single retained buffer would cost more resident memory than the
//     reloads it saves.
//   * an exact capacity match, so nothing is ever resized or reinterpreted.
//
// bench/ABIX/hashindex_build_bench.cpp measures all of it: `--reclaim` for the
// reclaim cadence, `--pattern` for the reload cadence itself, and an emptied
// window (-DSKL_ABIX_HASH_POOL_MIN_SLOTS=4294967295U) for the pool-on/pool-off
// comparison.
#ifndef SKL_ABIX_HASH_POOL_MIN_SLOTS
#  define SKL_ABIX_HASH_POOL_MIN_SLOTS 4'096U
#endif
#ifndef SKL_ABIX_HASH_POOL_MAX_SLOTS
#  define SKL_ABIX_HASH_POOL_MAX_SLOTS (1U << 20)
#endif

// Tested before the pool is touched at all: a table outside the window must not
// pay even the uncontended lock for a buffer the pool would refuse.
inline constexpr bool in_slot_pool_window(uint32_t capacity) noexcept {
    return capacity >= SKL_ABIX_HASH_POOL_MIN_SLOTS && capacity <= SKL_ABIX_HASH_POOL_MAX_SLOTS;
}

// A process-wide, single-slot recycle bin for `HashIndex` slot arrays.
//
// Lifetime: a buffer is handed to the pool by `HashIndex::destroy`, which already
// had to be a point where nothing can still be traversing the array - it is
// exactly where the slot array used to be deleted, and reclaim only runs after
// every reader has left the image. Recycling therefore adds no new requirement;
// the one caller that bypasses the grace period (`Object::force_unload`) already
// requires the caller to have excluded readers. The pool is deliberately *not*
// behind the per-Object writer lock: `destroy` also runs from RCU reclaim on the
// reclaiming thread and outside that lock, so the pool carries its own.
// Runtime-support accessor implemented in Pool.cpp. It is the only place that
// owns the process-wide SlotPool; keeping the storage out of this header is what
// prevents a hidden DSO from instantiating its own recycle bin.
struct RuntimeAccess;

struct SlotPool {
    HashSlot *slots = nullptr;
    uint32_t capacity = 0;
    uint32_t lock = 0;

    // The process-wide pool is owned by `abix-runtime-pool`.
    static SlotPool &instance() noexcept {
        return *static_cast<SlotPool *>(::abix_runtime_slot_pool(::abix_runtime_process()));
    }

    // Returns the parked buffer when it is an exact capacity match, otherwise
    // nullptr. The caller still has to clear it: the memset is required for
    // correctness, not just for tidiness, so it is not part of what the pool saves.
    HashSlot *take(uint32_t want) noexcept {
        lock_acquire();
        HashSlot *out = nullptr;
        if (slots != nullptr && capacity == want) {
            out = slots;
            slots = nullptr;
            capacity = 0;
        }
        unlock();
        return out;
    }

    // Parks `buf` when the window allows it, otherwise releases it. The slot
    // always ends up holding the most recently released buffer that fits the
    // window: a buffer of a *different* capacity is replaced rather than kept, so
    // one oversized or undersized load cannot disable recycling for the rest of
    // the process. A buffer of the same capacity is dropped instead, since the
    // parked one is equivalent and freeing is the cheaper outcome. Callers must
    // not touch `buf` afterwards.
    void offer(HashSlot *buf, uint32_t cap) noexcept {
        const bool fits = cap >= SKL_ABIX_HASH_POOL_MIN_SLOTS && cap <= SKL_ABIX_HASH_POOL_MAX_SLOTS;
        lock_acquire();
        if (buf != nullptr && fits && (slots == nullptr || capacity != cap)) {
            HashSlot *stale = slots;
            slots = buf;
            capacity = cap;
            buf = stale;
        }
        unlock();
        // Outside the lock: a free can be arbitrarily slow, and other builds must
        // not queue behind it.
        ::skl::abix::mem::dealloc(buf);
    }

private:
    friend struct RuntimeAccess;

    SlotPool() noexcept = default;
    ~SlotPool() { ::skl::abix::mem::dealloc(slots); }
    SlotPool(const SlotPool &) = delete;
    SlotPool &operator=(const SlotPool &) = delete;

    void lock_acquire() noexcept {
        while (!util::cas_relaxed(&lock, 0U, 1U)) {}
        SKL_ABIX_TSAN_ACQUIRE(this);
    }
    void unlock() noexcept {
        SKL_ABIX_TSAN_RELEASE(this);
        util::store_release(&lock, 0U);
    }
};

struct HashIndex {
    HashSlot *slots;
    uint32_t capacity;
    uint32_t mask;

    HashIndex() noexcept
        : slots(nullptr)
        , capacity(0)
        , mask(0) {}

    bool valid() const noexcept { return slots != nullptr; }

    void build(const Table &t) noexcept { ::abix_hash_index_build(::abix_runtime_process(), c_record(), c_table(t)); }

    void destroy() noexcept { ::abix_hash_index_destroy(::abix_runtime_process(), c_record()); }

private:
    ::abix_hash_index *c_record() noexcept { return reinterpret_cast<::abix_hash_index *>(this); }
    const ::abix_table *c_table(const Table &t) noexcept { return reinterpret_cast<const ::abix_table *>(&t); }
};

// ============================================================
// Linear scan (baseline)
// ============================================================

// `nh` is the name hash (`runtime::name_hash`). Callers that already know it
// (e.g. Function::resolve, which caches it) use this overload; the convenience
// overload below hashes `name` first.
inline LookupResult find_linear(
    const Table &t, const char *name, name_hash_t nh, sig_t sig, version_t ver, index_t &out) noexcept {
    return static_cast<LookupResult>(::abix_lookup_find_index(
        ::abix_runtime_process(), reinterpret_cast<const ::abix_table *>(&t), nullptr, name, nh, sig, ver, &out));
}

inline LookupResult find_linear(const Table &t, const char *name, sig_t sig, version_t ver, index_t &out) noexcept {
    if (!name) {
        out = ~index_t{0};
        return LookupResult::bad_Table;
    }
    return find_linear(t, name, name_hash(name), sig, ver, out);
}

inline const Entry *lookup_linear(const Table &t, const char *name, name_hash_t nh, sig_t sig) noexcept {
    return reinterpret_cast<const Entry *>(::abix_lookup_find_entry(
        ::abix_runtime_process(), reinterpret_cast<const ::abix_table *>(&t), nullptr, name, nh, sig));
}

// ============================================================
// Hash index lookup
// ============================================================

inline LookupResult find_hash(const Table &t, const HashIndex &idx, const char *name, name_hash_t nh, sig_t sig,
    version_t ver, index_t &out) noexcept {
    if (!idx.valid()) {
        out = ~index_t{0};
        return LookupResult::bad_Table;
    }
    return static_cast<LookupResult>(
        ::abix_lookup_find_index(::abix_runtime_process(), reinterpret_cast<const ::abix_table *>(&t),
            reinterpret_cast<const ::abix_hash_index *>(&idx), name, nh, sig, ver, &out));
}

inline LookupResult find_hash(
    const Table &t, const HashIndex &idx, const char *name, sig_t sig, version_t ver, index_t &out) noexcept {
    if (!name) {
        out = ~index_t{0};
        return LookupResult::bad_Table;
    }
    return find_hash(t, idx, name, name_hash(name), sig, ver, out);
}

inline const Entry *lookup_hash(
    const Table &t, const HashIndex &idx, const char *name, name_hash_t nh, sig_t sig) noexcept {
    if (!idx.valid()) return nullptr;
    return reinterpret_cast<const Entry *>(::abix_lookup_find_entry(::abix_runtime_process(),
        reinterpret_cast<const ::abix_table *>(&t), reinterpret_cast<const ::abix_hash_index *>(&idx), name, nh, sig));
}

// ============================================================
// Auto-select: Linear for small Tables, HashIndex for large Tables
// ============================================================

inline LookupResult find_index(const Table &t, const HashIndex &idx, const char *name, name_hash_t nh, sig_t sig,
    version_t ver, index_t &out) noexcept {
    return static_cast<LookupResult>(
        ::abix_lookup_find_index(::abix_runtime_process(), reinterpret_cast<const ::abix_table *>(&t),
            reinterpret_cast<const ::abix_hash_index *>(&idx), name, nh, sig, ver, &out));
}

inline LookupResult find_index(
    const Table &t, const HashIndex &idx, const char *name, sig_t sig, version_t ver, index_t &out) noexcept {
    if (!name) {
        out = ~index_t{0};
        return LookupResult::bad_Table;
    }
    return find_index(t, idx, name, name_hash(name), sig, ver, out);
}

// The C records are the wire layout of the C++ records above. A mismatch is a
// build break instead of a silent reinterpretation at the C ABI boundary.
static_assert(sizeof(HashSlot) == sizeof(::abix_hash_slot), "HashSlot must match abix_hash_slot");
static_assert(sizeof(HashIndex) == sizeof(::abix_hash_index), "HashIndex must match abix_hash_index");
static_assert(offsetof(HashIndex, slots) == offsetof(::abix_hash_index, slots), "HashIndex::slots offset changed");
static_assert(
    offsetof(HashIndex, capacity) == offsetof(::abix_hash_index, capacity), "HashIndex::capacity offset changed");
static_assert(offsetof(HashIndex, mask) == offsetof(::abix_hash_index, mask), "HashIndex::mask offset changed");
static_assert(sizeof(Entry) == sizeof(::abix_table_entry), "Entry must match abix_table_entry");
static_assert(offsetof(Entry, name) == offsetof(::abix_table_entry, name), "Entry::name offset changed");
static_assert(offsetof(Entry, sig) == offsetof(::abix_table_entry, sig), "Entry::sig offset changed");
static_assert(offsetof(Entry, version) == offsetof(::abix_table_entry, version), "Entry::version offset changed");
static_assert(offsetof(Entry, fnptr) == offsetof(::abix_table_entry, fnptr), "Entry::fnptr offset changed");
static_assert(offsetof(Entry, name_hash) == offsetof(::abix_table_entry, name_hash), "Entry::name_hash offset changed");
static_assert(offsetof(Entry, flags) == offsetof(::abix_table_entry, flags), "Entry::flags offset changed");
static_assert(sizeof(Table) == sizeof(::abix_table), "Table must match abix_table");
static_assert(offsetof(Table, count) == offsetof(::abix_table, count), "Table::count offset changed");
static_assert(offsetof(Table, magic) == offsetof(::abix_table, magic), "Table::magic offset changed");
static_assert(
    offsetof(Table, format_version) == offsetof(::abix_table, format_version), "Table::format_version offset changed");
static_assert(offsetof(Table, entries) == offsetof(::abix_table, entries), "Table::entries offset changed");
static_assert(static_cast<uint8_t>(LookupResult::ok) == ABIX_LOOKUP_OK, "LookupResult::ok value changed");
static_assert(
    static_cast<uint8_t>(LookupResult::not_found) == ABIX_LOOKUP_NOT_FOUND, "LookupResult::not_found value changed");
static_assert(static_cast<uint8_t>(LookupResult::sig_mismatch) == ABIX_LOOKUP_SIG_MISMATCH,
    "LookupResult::sig_mismatch value changed");
static_assert(static_cast<uint8_t>(LookupResult::version_mismatch) == ABIX_LOOKUP_VERSION_MISMATCH,
    "LookupResult::version_mismatch value changed");
static_assert(
    static_cast<uint8_t>(LookupResult::bad_Table) == ABIX_LOOKUP_BAD_TABLE, "LookupResult::bad_Table value changed");

}   // namespace skl::abix::runtime
#endif
