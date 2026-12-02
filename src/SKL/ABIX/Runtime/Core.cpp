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

// abix-runtime-rcu: process-wide RCU and module identity state.
//
// This is the only part of the runtime that must be shared by every DSO for
// correctness: one epoch domain, one reader registry and one monotonic module
// instance counter. The hash-index buffer pool has its own shared library
// (see Pool.cpp) so each state owner is a separate deployment unit.
//
// The C++ accessors in RCU/Domain.h and Interface/Lease.h stay inline for the
// hot path; they only cross this ABI to obtain the process-wide object on first
// use.

#include "SKL/ABIX/Runtime/RuntimeABI.h"

#include <cstddef>
#include <new>

#include "SKL/ABIX/RCU/Domain.h"
#include "SKL/ABIX/Util/Allocator.h"
#include "SKL/ABIX/Util/Atomic.h"
#include "SKL/ABIX/Util/Mem.h"
#include "SKL/ABIX/Util/Sync.h"
#include "SKL/MICS/Util/Allocator.h"

namespace {

// The opaque handle the C ABI hands out. It is deliberately not the Domain: a
// future host may want several runtimes, and the accessors already take the
// handle explicitly.
struct RuntimeHandle {
    uint32_t abi_version;
};

RuntimeHandle g_runtime{ABIX_RUNTIME_ABI_VERSION};

// ---------------------------------------------------------------- allocator
//
// Set-once process-wide table. `kUnset` means no allocation has happened and an
// adapter may still install a table. The first allocation from any DSO seals
// the default path so a later set() cannot create a free() mismatch.

enum : uint32_t {
    kAllocatorUnset = 0,
    kAllocatorSetting = 1,
    kAllocatorReady = 2,
    kAllocatorSealedDefault = 3,
};

// Plain storage, not std::atomic: the allocator state is read across DSOs and
// must keep a caller-defined layout. Constant initialisation also makes the
// state safe to read from operator new before any static constructor runs.
uint32_t g_allocator_state = kAllocatorUnset;
abix_allocator g_allocator{};

void *default_allocate(size_t size, size_t align) noexcept {
    // Reuse MICS's aligned malloc/free implementation instead of maintaining a
    // second normalize + posix_memalign/_aligned_malloc path. The policy owns
    // the alignment header, so deallocation must go through the same policy.
    return skl::mics::util::default_alloc_policy().allocate(size, align, nullptr);
}

void default_deallocate(void *ptr) noexcept { skl::mics::util::default_alloc_policy().deallocate(ptr, nullptr); }

inline uint32_t allocator_state() noexcept { return skl::abix::util::load_acquire(&g_allocator_state); }

void *allocate_persistent(size_t size, size_t align) noexcept {
    uint32_t state = allocator_state();
    for (;;) {
        if (state == kAllocatorReady) return g_allocator.allocate(g_allocator.context, size, align);
        if (state == kAllocatorSealedDefault) return default_allocate(size, align);
        if (state == kAllocatorSetting) {
            skl::abix::util::yield();
            state = allocator_state();
            continue;
        }
        if (skl::abix::util::compare_exchange_acq_rel(
                &g_allocator_state, state, static_cast<uint32_t>(kAllocatorSealedDefault)))
            return default_allocate(size, align);
    }
}

void *allocate_temporary(size_t size, size_t align) noexcept {
    uint32_t state = allocator_state();
    for (;;) {
        if (state == kAllocatorReady) {
            if (g_allocator.allocate_temporary != nullptr)
                return g_allocator.allocate_temporary(
                    g_allocator.temporary_context != nullptr ? g_allocator.temporary_context : g_allocator.context,
                    size, align);
            return g_allocator.allocate(g_allocator.context, size, align);
        }
        if (state == kAllocatorSealedDefault) return default_allocate(size, align);
        if (state == kAllocatorSetting) {
            skl::abix::util::yield();
            state = allocator_state();
            continue;
        }
        if (skl::abix::util::compare_exchange_acq_rel(
                &g_allocator_state, state, static_cast<uint32_t>(kAllocatorSealedDefault)))
            return default_allocate(size, align);
    }
}

void deallocate_persistent(void *ptr) noexcept {
    if (ptr == nullptr) return;
    uint32_t state = allocator_state();
    while (state == kAllocatorSetting) {
        skl::abix::util::yield();
        state = allocator_state();
    }
    if (state == kAllocatorReady)
        g_allocator.deallocate(g_allocator.context, ptr);
    else
        default_deallocate(ptr);
}

void deallocate_temporary(void *ptr) noexcept {
    if (ptr == nullptr) return;
    uint32_t state = allocator_state();
    while (state == kAllocatorSetting) {
        skl::abix::util::yield();
        state = allocator_state();
    }
    if (state == kAllocatorReady) {
        if (g_allocator.deallocate_temporary != nullptr)
            g_allocator.deallocate_temporary(
                g_allocator.temporary_context != nullptr ? g_allocator.temporary_context : g_allocator.context, ptr);
        else
            g_allocator.deallocate(g_allocator.context, ptr);
    } else {
        default_deallocate(ptr);
    }
}

skl::abix::rcu::Domain &domain_storage() noexcept {
    // The domain is intentionally immortal. Thread-exit TLS destructors may run
    // after ordinary static destruction; releasing a reader slot must never
    // touch a destroyed Domain.
    static skl::abix::rcu::Domain *domain = skl::abix::mem::create<skl::abix::rcu::Domain>();
    return *domain;
}

}   // namespace

namespace {

uint64_t next_module_id() noexcept {
    static uint64_t counter = 0;
    return skl::abix::util::inc_acq_rel(&counter);
}

// The per-thread reader slot. The domain owns a fixed slot array; this TLS
// object claims one slot on first use and releases it at thread exit, so the
// table is bounded and reusable. The destructor lives here, in the
// always-loaded support library, not in whichever DSO first called enter().
struct ThreadSlot {
    skl::abix::rcu::ThreadState *state = nullptr;

    ThreadSlot() noexcept = default;
    ThreadSlot(const ThreadSlot &) = delete;
    ThreadSlot &operator=(const ThreadSlot &) = delete;

    ~ThreadSlot() {
        if (state != nullptr) domain_storage().release_reader(state);
    }
};

// Portable domain operations. `Domain` itself stays a C++ type: these two
// entries are the only hot-path operations a consumer needs to run without
// including the class layout. The table is process-wide and has static
// lifetime, so a consumer can cache the pointer without owning it.
uint8_t domain_api_enter(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    return rcu_domain != nullptr && rcu_domain->enter() ? 1U : 0U;
}

void domain_api_exit(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    if (rcu_domain != nullptr) rcu_domain->exit();
}

const abix_domain_api g_domain_api{
    ABIX_DOMAIN_API_VERSION,
    static_cast<uint32_t>(sizeof(abix_domain_api)),
    domain_api_enter,
    domain_api_exit,
};

}   // namespace

extern "C" {

ABIX_RUNTIME_API uint32_t abix_runtime_abi_version(void) { return g_runtime.abi_version; }

ABIX_RUNTIME_API abix_runtime *abix_runtime_process(void) { return reinterpret_cast<abix_runtime *>(&g_runtime); }

ABIX_RUNTIME_API void *abix_runtime_domain(abix_runtime *runtime) {
    if (runtime == nullptr) return nullptr;
    return &domain_storage();
}

ABIX_RUNTIME_API abix_domain *abix_runtime_domain_handle(abix_runtime *runtime) {
    return reinterpret_cast<abix_domain *>(abix_runtime_domain(runtime));
}

ABIX_RUNTIME_API const abix_domain_api *abix_runtime_domain_api(void) { return &g_domain_api; }

ABIX_RUNTIME_API uint64_t abix_runtime_next_module_id(abix_runtime *runtime) {
    if (runtime == nullptr) return 0;
    return next_module_id();
}

ABIX_RUNTIME_API abix_rcu_thread *abix_runtime_rcu_thread(abix_runtime *runtime) {
    if (runtime == nullptr) return nullptr;
    thread_local ThreadSlot slot;
    if (slot.state == nullptr) slot.state = domain_storage().acquire_reader();
    return reinterpret_cast<abix_rcu_thread *>(slot.state);
}

ABIX_RUNTIME_API const abix_rcu_layout *abix_runtime_rcu_layout(void) {
    static const abix_rcu_layout layout{
        ABIX_RUNTIME_RCU_LAYOUT_VERSION,
        SKL_ABIX_RCU_MAX_READERS,
        SKL_ABIX_CACHE_LINE_SIZE,
        static_cast<uint32_t>(sizeof(skl::abix::rcu::ThreadState)),
        static_cast<uint32_t>(sizeof(skl::abix::rcu::Epoch)),
        static_cast<uint32_t>(alignof(skl::abix::rcu::Epoch)),
    };
    return &layout;
}

ABIX_ALLOCATOR_API abix_allocator_result abix_allocator_set(const abix_allocator *allocator) {
    if (allocator == nullptr
        || allocator->abi_version != ABIX_ALLOCATOR_ABI_VERSION
        || allocator->struct_size < sizeof(abix_allocator)
        || allocator->allocate == nullptr
        || allocator->deallocate == nullptr)
        return ABIX_ALLOCATOR_INVALID;
    // The temporary pair is optional, but half a pair is a configuration error.
    if ((allocator->allocate_temporary == nullptr) != (allocator->deallocate_temporary == nullptr))
        return ABIX_ALLOCATOR_INVALID;

    uint32_t expected = kAllocatorUnset;
    if (!skl::abix::util::compare_exchange_acq_rel(
            &g_allocator_state, expected, static_cast<uint32_t>(kAllocatorSetting))) {
        if (expected == kAllocatorReady || expected == kAllocatorSetting) return ABIX_ALLOCATOR_ALREADY_SET;
        return ABIX_ALLOCATOR_TOO_LATE;
    }
    g_allocator = *allocator;
    skl::abix::util::store_release(&g_allocator_state, kAllocatorReady);
    return ABIX_ALLOCATOR_OK;
}

ABIX_ALLOCATOR_API const abix_allocator *abix_allocator_get(void) {
    return allocator_state() == kAllocatorReady ? &g_allocator : nullptr;
}

ABIX_ALLOCATOR_API void *abix_allocator_alloc(size_t size, size_t align) { return allocate_persistent(size, align); }

ABIX_ALLOCATOR_API void abix_allocator_free(void *ptr) { deallocate_persistent(ptr); }

ABIX_ALLOCATOR_API void *abix_allocator_alloc_temporary(size_t size, size_t align) {
    return allocate_temporary(size, align);
}

ABIX_ALLOCATOR_API void abix_allocator_free_temporary(void *ptr) { deallocate_temporary(ptr); }

}   // extern "C"
