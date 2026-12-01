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
// instance counter. The hash-index buffer pool and the diagnostics error slot
// have their own shared libraries (see runtime_pool.cpp and
// runtime_diagnostics.cpp) so each state owner is a separate deployment unit.
//
// The C++ accessors in RCU/Domain.h and Interface/Lease.h stay inline for the
// hot path; they only cross this ABI to obtain the process-wide object on first
// use.

#include "SKL/ABIX/Runtime/RuntimeABI.h"

#include <new>

#include "SKL/ABIX/RCU/Domain.h"
#include "SKL/ABIX/Util/Atomic.h"

namespace {

// The opaque handle the C ABI hands out. It is deliberately not the Domain: a
// future host may want several runtimes, and the accessors already take the
// handle explicitly.
struct RuntimeHandle {
    uint32_t abi_version;
};

RuntimeHandle g_runtime{ABIX_RUNTIME_ABI_VERSION};

skl::abix::rcu::Domain &domain_storage() noexcept {
    // The domain is intentionally immortal. Thread-exit TLS destructors may run
    // after ordinary static destruction; releasing a reader slot must never
    // touch a destroyed Domain.
    static skl::abix::rcu::Domain *domain = new (std::nothrow) skl::abix::rcu::Domain{};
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
// table is bounded and reusable (RT-04). The destructor lives here, in the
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

}   // namespace

extern "C" {

ABIX_RUNTIME_API uint32_t abix_runtime_abi_version(void) { return g_runtime.abi_version; }

ABIX_RUNTIME_API abix_runtime *abix_runtime_process(void) { return reinterpret_cast<abix_runtime *>(&g_runtime); }

ABIX_RUNTIME_API void *abix_runtime_domain(abix_runtime *runtime) {
    if (runtime == nullptr) return nullptr;
    return &domain_storage();
}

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

}   // extern "C"
