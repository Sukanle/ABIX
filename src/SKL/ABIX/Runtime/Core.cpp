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

#include "SKL/ABIX/CABI/Runtime.h"

#include <cstddef>
#include <new>
#include <thread>

#include "SKL/ABIX/RCU/Domain.h"
#include "SKL/ABIX/CABI/Allocator.h"
#include "SKL/ABIX/Util/Atomic.h"
#include "SKL/ABIX/Util/Mem.h"
#include "SKL/ABIX/Util/Sync.h"
#include "SKL/MICS/Util/Allocator.h"

namespace skl::abix::rcu {

// The compiled writer-side algorithms. The public `Domain` methods in the header
// are inline wrappers over `abix_domain_api`; this accessor is the one place that
// calls the private implementation methods directly.
struct DomainAccess {
    static void retire(Domain &domain, void *object, ReclaimFn reclaim) noexcept {
        domain.retire_impl(object, reclaim, ReclaimClass::batched);
    }
    static void retire_eager(Domain &domain, void *object, ReclaimFn reclaim) noexcept {
        domain.retire_impl(object, reclaim, ReclaimClass::eager);
    }
    static uint64_t retire_token(Domain &domain, void *object, ReclaimFn reclaim) noexcept {
        return domain.retire_impl(object, reclaim, ReclaimClass::batched);
    }
    static void synchronize(Domain &domain) noexcept { domain.synchronize_impl(false); }
    static void synchronize_eager(Domain &domain) noexcept { domain.synchronize_impl(true); }
    static bool synchronize_until(Domain &domain, Deadline deadline) noexcept {
        return domain.synchronize_until_impl(deadline);
    }
    static void try_collect(Domain &domain) noexcept { domain.try_collect_impl(); }
    static Domain::Stats stats(Domain &domain) noexcept { return domain.stats_impl(); }
    static void reset_stats(Domain &domain) noexcept { domain.reset_stats_impl(); }
};

void Domain::synchronize_impl(bool eager) noexcept {
    if (!shared_layout_ok()) return;
    if (in_reclaim()) return;
    lock_writer();
    publish_local_batch_locked();

    if (util::load_relaxed(&_epoch.sync) != 0) {
        // Counted as an attempt: the caller asked for a synchronize and found the
        // advancement held. (For the batched entry point we cannot know whether the
        // batch gate would have let it advance without disturbing `_sync_count`, so
        // this is counted as an attempt even when the cadence was not yet due.)
        if constexpr (stats_enabled()) {
            util::inc_relaxed(&_counters.advance_attempts);
            util::inc_relaxed(&_counters.advance_contentions);
        }
        unlock_writer();
        while (util::load_acquire(&_epoch.sync) != 0) {}
        return;
    }

    if (!eager) {
        ++_sync_count;
        if (_sync_count < SKL_ABIX_RCU_EPOCH_BATCH) {
            unlock_writer();
            return;
        }
        _sync_count = 0;
    }

    if constexpr (stats_enabled()) {
        util::inc_relaxed(&_counters.advance_attempts);
    }

    uint64_t old_epoch = util::load_seq_cst(&_epoch.global);
    util::inc_seq_cst(&_epoch.global);
    util::store_release(&_epoch.sync, old_epoch + 1);
    unlock_writer();

    while (!readers_passed(old_epoch)) {}

    RetiredBatch batch;
    lock_writer();
    batch = take_retired_locked(old_epoch, eager ? ReclaimClass::eager : ReclaimClass::batched);
    util::store_release(&_epoch.sync, 0);
    unlock_writer();
    run_reclaim(batch);
}

bool Domain::synchronize_until_impl(Deadline deadline) noexcept {
    if (!shared_layout_ok()) return false;
    if (in_reclaim()) return false;
    // Diagnostics: the wait for the advancement is timed from the first contended
    // attempt, so a first-try success records nothing (there was no wait). Only the
    // bounded caller is timed at all; the unbounded `synchronize()` path does not
    // pay for this.
    bool waiting = false;
    uint64_t wait_start_ns = 0;

    for (;;) {
        uint64_t old_epoch = 0;
        if (!begin_advance(old_epoch)) {
            // Another writer owns the advancement: this thread waits, retries, or
            // gives up, and it never clears a `sync` it does not own.
            if constexpr (stats_enabled()) {
                if (!waiting) {
                    waiting = true;
                    wait_start_ns = detail::monotonic_now_ns();
                }
                util::inc_relaxed(&_counters.advance_retries);
            }
            if (deadline.bounded() && deadline.expired()) {
                // Timed out waiting for the advancement itself: distinct from a
                // grace-period timeout, which means the advancement was ours.
                if constexpr (stats_enabled()) {
                    util::inc_relaxed(&_counters.advance_timeouts);
                    note_max_wait_ns(detail::monotonic_now_ns() - wait_start_ns);
                }
                return false;
            }
            continue;
        }

        if constexpr (stats_enabled()) {
            if (waiting) note_max_wait_ns(detail::monotonic_now_ns() - wait_start_ns);
        }

        // This thread owns the advancement from here on and must clear `sync` on
        // every path out. The clock is polled rather than read per iteration so an
        // unbounded wait costs nothing: `expired()` on a `never()` deadline is a
        // single register compare.
        unsigned polls = 0;
        bool proven = true;
        while (!readers_passed(old_epoch)) {
            if ((++polls & 0xFFu) == 0 && deadline.expired()) {
                proven = false;
                break;
            }
            // A bounded wait must not monopolize a CPU: on a single-core or
            // oversubscribed host the reader needs CPU time to leave its
            // section, otherwise the writer only ever sees its own deadline.
            if ((polls & 0x3FFu) == 0) std::this_thread::yield();
        }

        if constexpr (stats_enabled()) {
            if (!proven) util::inc_relaxed(&_counters.grace_period_timeouts);
        }

        // On a proven grace period both classes are collected (the return value still
        // promises only the grace period: `collect` may early-out on its watermark, and
        // callbacks run for as long as they run).
        end_advance(old_epoch, /*collect_now=*/proven);
        return proven;
    }
}

void Domain::try_collect_impl() noexcept {
    if (!shared_layout_ok()) return;
    // Reclaim callbacks run outside the writer lock; a callback that calls
    // back into the domain must not start a nested collection.
    if (in_reclaim()) return;
    if (!try_lock_writer()) return;

    publish_local_batch_locked();

    uint64_t current_epoch = util::load_relaxed(&_epoch.global);
    unlock_writer();

    uint64_t min_epoch = current_epoch;
    const uint32_t high_water = util::load_acquire(&_reader.high_water);
    for (uint32_t i = 0; i < high_water && i < reader_capacity(); ++i) {
        const ThreadState &t = _threads[i];
        if (util::load_acquire(&t.state) == 0) continue;
        const uint64_t e = util::load_acquire(&t.epoch);
        if (e != 0 && e < min_epoch) min_epoch = e;
    }

    if (min_epoch > 1) {
        RetiredBatch eager;
        RetiredBatch batched;
        lock_writer();
        eager = take_retired_locked(min_epoch - 1, ReclaimClass::eager);
        batched = take_retired_locked(min_epoch - 1, ReclaimClass::batched);
        unlock_writer();
        run_reclaim(eager);
        run_reclaim(batched);
    }
}

Domain::Stats Domain::stats_impl() noexcept {
    Stats snapshot;
    if (!shared_layout_ok()) return snapshot;
    if constexpr (stats_enabled()) {
        lock_writer();
        snapshot.advance_attempts = util::load_relaxed(&_counters.advance_attempts);
        snapshot.advance_contentions = util::load_relaxed(&_counters.advance_contentions);
        snapshot.advance_retries = util::load_relaxed(&_counters.advance_retries);
        snapshot.advance_timeouts = util::load_relaxed(&_counters.advance_timeouts);
        snapshot.advance_max_wait_ns = util::load_relaxed(&_counters.advance_max_wait_ns);
        snapshot.grace_period_timeouts = util::load_relaxed(&_counters.grace_period_timeouts);

        const uint64_t now = detail::monotonic_now_ns();
        for (const RetiredNode *n = _reader.retired; n; n = n->next) {
            ++snapshot.retired_backlog;
            if (n->retired_at_ns != 0) {
                const uint64_t age = now - n->retired_at_ns;
                if (age > snapshot.retired_oldest_age_ns) snapshot.retired_oldest_age_ns = age;
            }
        }
        // Active claimed reader slots. Slots are reused after thread exit, so
        // this does not grow with the number of threads the host has ever
        // created.
        snapshot.registered_threads = util::load_relaxed(&_reader.active);
        unlock_writer();
    }
    return snapshot;
}

void Domain::reset_stats_impl() noexcept {
    if constexpr (stats_enabled()) {
        lock_writer();
        util::store_relaxed(&_counters.advance_attempts, 0ULL);
        util::store_relaxed(&_counters.advance_contentions, 0ULL);
        util::store_relaxed(&_counters.advance_retries, 0ULL);
        util::store_relaxed(&_counters.advance_timeouts, 0ULL);
        util::store_relaxed(&_counters.advance_max_wait_ns, 0ULL);
        util::store_relaxed(&_counters.grace_period_timeouts, 0ULL);
        unlock_writer();
    }
}

}   // namespace skl::abix::rcu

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

// Portable domain operations. `Domain` itself stays a C++ type: these entries
// are the operations a consumer can run without including the class layout. The
// table is process-wide and has static lifetime, so a consumer can cache the
// pointer without owning it. Enter/exit stay on the hot path; the writer-side
// entries are the compiled slow path in `abix-runtime-rcu`.
uint8_t domain_api_enter(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    return rcu_domain != nullptr && rcu_domain->enter() ? 1U : 0U;
}

void domain_api_exit(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    if (rcu_domain != nullptr) rcu_domain->exit();
}

void domain_api_synchronize(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    if (rcu_domain != nullptr) skl::abix::rcu::DomainAccess::synchronize(*rcu_domain);
}

void domain_api_retire(abix_domain *domain, void *object, void (*reclaim)(void *)) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    if (rcu_domain != nullptr)
        skl::abix::rcu::DomainAccess::retire(*rcu_domain, object, reinterpret_cast<skl::abix::rcu::ReclaimFn>(reclaim));
}

void domain_api_retire_eager(abix_domain *domain, void *object, void (*reclaim)(void *)) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    if (rcu_domain != nullptr)
        skl::abix::rcu::DomainAccess::retire_eager(
            *rcu_domain, object, reinterpret_cast<skl::abix::rcu::ReclaimFn>(reclaim));
}

uint64_t domain_api_retire_token(abix_domain *domain, void *object, void (*reclaim)(void *)) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    return rcu_domain != nullptr ? skl::abix::rcu::DomainAccess::retire_token(
                                       *rcu_domain, object, reinterpret_cast<skl::abix::rcu::ReclaimFn>(reclaim))
                                 : 0;
}

void domain_api_synchronize_eager(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    if (rcu_domain != nullptr) skl::abix::rcu::DomainAccess::synchronize_eager(*rcu_domain);
}

uint8_t domain_api_synchronize_until(abix_domain *domain, uint64_t deadline_at) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    if (rcu_domain == nullptr) return 0;
    return skl::abix::rcu::DomainAccess::synchronize_until(
               *rcu_domain, skl::abix::rcu::Deadline::from_units(deadline_at))
             ? 1U
             : 0U;
}

void domain_api_try_collect(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    if (rcu_domain != nullptr) skl::abix::rcu::DomainAccess::try_collect(*rcu_domain);
}

void domain_api_stats(abix_domain *domain, abix_rcu_stats *out) {
    if (out == nullptr) return;
    *out = abix_rcu_stats{};
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    if (rcu_domain == nullptr) return;
    const skl::abix::rcu::Domain::Stats stats = skl::abix::rcu::DomainAccess::stats(*rcu_domain);
    out->advance_attempts = stats.advance_attempts;
    out->advance_contentions = stats.advance_contentions;
    out->advance_retries = stats.advance_retries;
    out->advance_timeouts = stats.advance_timeouts;
    out->advance_max_wait_ns = stats.advance_max_wait_ns;
    out->grace_period_timeouts = stats.grace_period_timeouts;
    out->retired_backlog = stats.retired_backlog;
    out->retired_oldest_age_ns = stats.retired_oldest_age_ns;
    out->registered_threads = stats.registered_threads;
}

void domain_api_reset_stats(abix_domain *domain) {
    auto *rcu_domain = reinterpret_cast<skl::abix::rcu::Domain *>(domain);
    if (rcu_domain != nullptr) skl::abix::rcu::DomainAccess::reset_stats(*rcu_domain);
}

const abix_domain_api g_domain_api{
    ABIX_DOMAIN_API_VERSION,
    static_cast<uint32_t>(sizeof(abix_domain_api)),
    domain_api_enter,
    domain_api_exit,
    domain_api_retire,
    domain_api_retire_eager,
    domain_api_retire_token,
    domain_api_synchronize,
    domain_api_synchronize_eager,
    domain_api_synchronize_until,
    domain_api_try_collect,
    domain_api_stats,
    domain_api_reset_stats,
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
