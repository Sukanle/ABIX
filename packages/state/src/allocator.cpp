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

module;

#include "SKL/ABIX/CABI/Allocator.h"

module skl.abix.rcu.core;

import std.compat;
import skl.mics.utils;

namespace {

// ---------------------------------------------------------------- allocator
//
// Set-once process-wide table. `kUnset` means no allocation has happened and an
// adapter may still install a table. The first allocation from any DSO seals
// the default path so a later set() cannot create a free() mismatch.
//
// This is the only definition of the allocator in the process. Every other DSO
// leaves `abix_allocator_*` undefined and links `libabix-state`, so all modules
// observe the same table. Keeping the state in a static library duplicated it
// into each image and let each DSO seal a different copy.

enum : uint32_t {
    kAllocatorUnset = 0,
    kAllocatorSetting = 1,
    kAllocatorReady = 2,
    kAllocatorSealedDefault = 3,
};

// Constant-initialised so the default path is usable from operator new before
// any dynamic constructor has run.
std::atomic<uint32_t> g_allocator_state{kAllocatorUnset};
abix_allocator g_allocator{};

void *default_allocate(size_t size, size_t align) noexcept {
    // Reuse MICS's aligned malloc/free implementation instead of maintaining a
    // second normalize + posix_memalign/_aligned_malloc path. The policy owns
    // the alignment header, so deallocation must go through the same policy.
    return skl::mics::utils::default_alloc_policy().allocate(size, align, nullptr);
}

void default_deallocate(void *ptr) noexcept { skl::mics::utils::default_alloc_policy().deallocate(ptr, nullptr); }

inline uint32_t allocator_state() noexcept { return g_allocator_state.load(std::memory_order_acquire); }

inline bool seal_default(uint32_t &state) noexcept {
    return g_allocator_state.compare_exchange_strong(
        state, static_cast<uint32_t>(kAllocatorSealedDefault), std::memory_order_acq_rel, std::memory_order_acquire);
}

void *allocate_persistent(size_t size, size_t align) noexcept {
    uint32_t state = allocator_state();
    for (;;) {
        if (state == kAllocatorReady) return g_allocator.allocate(g_allocator.context, size, align);
        if (state == kAllocatorSealedDefault) return default_allocate(size, align);
        if (state == kAllocatorSetting) {
            std::this_thread::yield();
            state = allocator_state();
            continue;
        }
        if (seal_default(state)) return default_allocate(size, align);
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
            std::this_thread::yield();
            state = allocator_state();
            continue;
        }
        if (seal_default(state)) return default_allocate(size, align);
    }
}

void deallocate_persistent(void *ptr) noexcept {
    if (ptr == nullptr) return;
    uint32_t state = allocator_state();
    while (state == kAllocatorSetting) {
        std::this_thread::yield();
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
        std::this_thread::yield();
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

}   // namespace

extern "C" {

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
    if (!g_allocator_state.compare_exchange_strong(
            expected, static_cast<uint32_t>(kAllocatorSetting), std::memory_order_acq_rel, std::memory_order_acquire)) {
        if (expected == kAllocatorReady || expected == kAllocatorSetting) return ABIX_ALLOCATOR_ALREADY_SET;
        return ABIX_ALLOCATOR_TOO_LATE;
    }
    g_allocator = *allocator;
    g_allocator_state.store(static_cast<uint32_t>(kAllocatorReady), std::memory_order_release);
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
