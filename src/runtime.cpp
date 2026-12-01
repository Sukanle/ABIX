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

// libabix-runtime: the process-wide state that must not live in a header-local
// static (RT-01). See SKL/ABIX/Runtime/RuntimeABI.h for the contract.
//
// The C++ accessors in RCU/Domain.h, Runtime/Search.h and Interface/Lease.h stay
// inline for the hot path; they only cross this ABI to obtain the process-wide
// object on first use.

#include "SKL/ABIX/Runtime/RuntimeABI.h"

#include <new>

#include "SKL/ABIX/RCU/Domain.h"
#include "SKL/ABIX/Runtime/Search.h"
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
    // Function-local static: constructed on first use, destroyed at process
    // exit in the runtime library that every DSO shares.
    static skl::abix::rcu::Domain domain;
    return domain;
}

}   // namespace

namespace skl::abix::runtime {

struct RuntimeAccess {
    static SlotPool &process_instance() noexcept {
        static SlotPool pool;
        return pool;
    }
};

}   // namespace skl::abix::runtime

namespace {

skl::abix::runtime::SlotPool &slot_pool_storage() noexcept {
    return skl::abix::runtime::RuntimeAccess::process_instance();
}

uint64_t next_module_id() noexcept {
    static uint64_t counter = 0;
    return skl::abix::util::inc_acq_rel(&counter);
}

// The per-thread reader slot. The node itself is heap-allocated and deliberately
// never freed: the domain's reader list is scanned without its writer lock, so a
// node cannot be unlinked while another thread walks `next` (the no-unregister
// rule documented in Domain.h). TLS storage would be reused by the next thread on
// the same slot, which would corrupt that list; a stable heap node with
// `epoch == 0` after exit is the safe form. The TLS destructor lives here, in the
// always-loaded support library, so a plugin unload cannot leave it pointing into
// unmapped code.
struct ThreadSlot {
    skl::abix::rcu::ThreadState *state = nullptr;

    ThreadSlot() noexcept = default;
    ThreadSlot(const ThreadSlot &) = delete;
    ThreadSlot &operator=(const ThreadSlot &) = delete;

    ~ThreadSlot() {
        if (state != nullptr) skl::abix::util::store_seq_cst(&state->epoch, uint64_t{0});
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

ABIX_RUNTIME_API void *abix_runtime_slot_pool(abix_runtime *runtime) {
    if (runtime == nullptr) return nullptr;
    return &slot_pool_storage();
}

ABIX_RUNTIME_API uint64_t abix_runtime_next_module_id(abix_runtime *runtime) {
    if (runtime == nullptr) return 0;
    return next_module_id();
}

ABIX_RUNTIME_API abix_rcu_thread *abix_runtime_rcu_thread(abix_runtime *runtime) {
    if (runtime == nullptr) return nullptr;
    thread_local ThreadSlot slot;
    if (slot.state == nullptr) {
        slot.state = new (std::nothrow) skl::abix::rcu::ThreadState{};
        if (slot.state == nullptr) return nullptr;
    }
    return reinterpret_cast<abix_rcu_thread *>(slot.state);
}

}   // extern "C"
